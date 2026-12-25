/*++

Module Name:

    RecognizerMatch.cpp

Abstract:

    Finds the entities of a model in a text. Words and expressions give the first entities, others
    are put together from those. Every one has a score, which depends on what else is near it, so
    this goes on in rounds where something changed.

Environment:

    Any program, plain C++

--*/

#include "RecognizerModel.h"

namespace Recognizer
{
bool
Above(double a,
      double b)
{
    return a > b && fabs(a - b) > Tiny;
}

namespace
{
constexpr double LeastScore = 0.1;

//
// Types every model can use: where the text and its lines begin and end.
//
constexpr int TypeTextStart = -2;
constexpr int TypeTextEnd = -3;
constexpr int TypeLineStart = -4;
constexpr int TypeLineEnd = -5;

//
// Bits of Rule::flags.
//
constexpr int RuleManyWordsFirst = 0x40;
constexpr int RuleInPart = 0x1E00;
constexpr int RulePartStartsAtWord = 0xC00;
constexpr int RulePartEndsAtWord = 0x1400;

//
// Bits of Neighbour::flags.
//
constexpr int NearStartsInside = 0x10;
constexpr int NearEndsInside = 0x20;
constexpr int NearInPart = 0x40;

class Matcher
{
  public:
    Matcher(Model const &model,
            std::wstring const &text,
            SYSTEMTIME const &now)
        : m_model(model), m_text(text), m_tokens(Tokenize(model, text)),
          m_values(model, text, now), m_here(m_tokens.size()), m_changed(m_tokens.size()),
          m_dirty(m_tokens.size())
    {
    }

    std::vector<Found> Run();

  private:
    using Parts = std::vector<Entity *>;

    int
    Count() const
    {
        return static_cast<int>(m_tokens.size());
    }

    void AddLines();
    void AddMark(int type,
                 int at);
    void FromTokens(int round);
    void FromEntities();
    void Rescore();
    void Spread(bool clear);

    std::unique_ptr<Value> Fits(Predicate const &predicate,
                                int at) const;
    bool Fits(Detector const &detector,
              int at,
              std::vector<std::unique_ptr<Value>> &values) const;
    bool Fits(Detector const &detector,
              int at,
              Entity *first,
              Parts &parts) const;
    Entity *Make(Detector const &detector,
                 int at);
    Entity *Make(Detector const &detector,
                 int at,
                 Parts const &parts);

    bool Worth(Detector const &detector,
               int at) const;
    double Score(Detector const &detector,
                 int at,
                 Entity *entity,
                 bool keep,
                 Parts const &parts,
                 std::vector<double> *scores);
    double Score(Feature const &feature,
                 int first,
                 int partFrom,
                 int partTo,
                 bool inPart,
                 Entity *entity,
                 bool keep);
    bool IsNear(Neighbour const &near_,
                int first,
                int partFrom,
                int partTo,
                bool inPart,
                Entity *entity,
                bool keep);
    bool FindPart(Detector const &detector,
                  Parts const &parts,
                  int &from,
                  int &to);
    static double Total(Entity *entity,
                        double score);
    void Update(Entity *entity,
                bool keep);

    void Offer(Entity *entity);
    bool HasValue(Entity *entity);
    bool Beats(Entity *entity);
    void Add(Entity *entity);
    void Mark(Entity *entity);
    void Remove(Entity *old,
                Entity *with,
                bool known);
    void MoveStart(Entity *entity,
                   int at);
    static void MoveEnd(Entity *entity);

    void SetPlace(Entity *entity,
                  Found &found);
    Entity *Find(Entity *from,
                 std::wstring const &type) const;

    Model const &m_model;
    std::wstring const &m_text;
    std::vector<Token> m_tokens;
    Evaluator m_values;
    std::deque<Entity> m_entities;
    std::deque<Rule> m_markRules;
    std::deque<Detector> m_marks;
    std::map<int, Parts> m_byType;
    std::set<int> m_unsorted;
    std::vector<std::map<int, Entity *>> m_here;
    std::vector<int> m_changed;
    std::vector<bool> m_dirty;
    std::map<int, Entity *> m_leaving;
    bool m_more = false;
};

bool
Better(Entity *a,
       Entity *b)
{
    if (Above(a->score, b->score) || Above(b->score, a->score))
    {
        return a->score > b->score;
    }
    return a->first->start == b->first->start && a->Length() > b->Length();
}

bool
Overlap(Entity *a,
        Entity *b)
{
    return a->first->start < b->first->start + b->Length() &&
           b->first->start < a->first->start + a->Length();
}

/*++

Routine Description:

    Whether a predicate matches from a token on.

--*/

std::unique_ptr<Value>
Matcher::Fits(Predicate const &predicate,
              int at) const
{
    auto value = std::make_unique<Value>();
    auto flags = predicate.flags;
    value->flags = (flags & 0xF) | (flags >> 10 << 4);
    value->tokens.push_back(&m_tokens[at]);
    if (predicate.test == Predicate::Expression)
    {
        return predicate.pattern.Matches(m_tokens[at].text) ? std::move(value) : nullptr;
    }

    auto words = static_cast<int>(predicate.words.size());
    if (at + words > Count())
    {
        return nullptr;
    }
    auto differ = [&predicate](std::wstring const &word, std::wstring const &text)
    {
        NoCase less;
        return predicate.exactCase ? word != text : less(word, text) || less(text, word);
    };
    if (differ(predicate.words[0], m_tokens[at].text))
    {
        return nullptr;
    }
    auto types = predicate.TokenTypes();
    for (int next = at + 1; static_cast<int>(value->tokens.size()) < words; next++)
    {
        auto left = words - static_cast<int>(value->tokens.size());
        auto group = value->tokens.back()->group + 1;
        while (next < Count() &&
               (m_tokens[next].group < group || (m_tokens[next].types & types) != types))
        {
            next++;
        }
        if (Count() - next < left ||
            (types == TokenPunctuation && m_tokens[next].group > group))
        {
            return nullptr;
        }
        if (differ(predicate.words[words - left], m_tokens[next].text))
        {
            return nullptr;
        }
        value->tokens.push_back(&m_tokens[next]);
    }
    return value;
}

/*++

Routine Description:

    Whether the predicates of a detector match one after the other. Optional ones may be missing.

--*/

bool
Matcher::Fits(Detector const &detector,
              int at,
              std::vector<std::unique_ptr<Value>> &values) const
{
    values.clear();
    values.resize(detector.predicates.size());
    values[0] = Fits(*detector.predicates[0], at);
    if (!values[0])
    {
        return false;
    }
    auto before = detector.predicates[0];
    auto last = values[0].get();
    for (size_t i = 1; i < values.size(); i++)
    {
        auto &predicate = *detector.predicates[i];
        auto types = predicate.TokenTypes();
        auto start = last->tokens.back()->End();
        auto next = at + 1;
        auto skip = false;
        for (; next < Count(); next++)
        {
            auto &token = m_tokens[next];
            if (token.start < start)
            {
                continue;
            }
            if ((token.types & types) == types)
            {
                break;
            }
            if ((token.types & before->TokenTypes()) == before->TokenTypes())
            {
                skip = true;
                break;
            }
        }
        if (skip)
        {
            if (!predicate.Optional())
            {
                return false;
            }
            continue;
        }
        if (next >= Count())
        {
            for (; i < values.size(); i++)
            {
                if (!detector.predicates[i]->Optional())
                {
                    return false;
                }
            }
            return true;
        }
        if (auto value = Fits(predicate, next))
        {
            before = &predicate;
            last = value.get();
            values[i] = std::move(value);
            at = next;
        }
        else if (!predicate.Optional())
        {
            return false;
        }
    }
    return true;
}

/*++

Routine Description:

    The same with entities that were already found.

--*/

bool
Matcher::Fits(Detector const &detector,
              int at,
              Entity *first,
              Parts &parts) const
{
    auto &predicates = detector.predicates;
    parts.clear();
    auto group = first->first->group;
    size_t i = 0;
    while (i < predicates.size() && at < Count())
    {
        while (at < Count() && (m_tokens[at].text.empty() || m_tokens[at].group < group))
        {
            at++;
        }
        if (at >= Count() || m_tokens[at].group > group)
        {
            break;
        }
        Entity *found = nullptr;
        auto next = at;
        for (; next < Count() && m_tokens[next].group == group; next++)
        {
            auto here = m_here[next].find(predicates[i]->entity);
            if (here != m_here[next].end())
            {
                found = here->second;
                break;
            }
        }
        if (found)
        {
            parts.resize(predicates.size());
            parts[i] = found;
            at = next;
            auto end = found->first->start + found->Length();
            while (next < Count() && m_tokens[next].start < end)
            {
                next++;
            }
            if (next >= Count())
            {
                //
                // The text ends with this part.
                //
                break;
            }
            group = m_tokens[next].group;
        }
        else if (!predicates[i]->Optional())
        {
            return false;
        }
        i++;
    }
    if (parts.empty())
    {
        return false;
    }
    for (; i < predicates.size(); i++)
    {
        if (!parts[i] && !predicates[i]->Optional())
        {
            return false;
        }
    }
    return true;
}

Entity *
Matcher::Make(Detector const &detector,
              int at)
{
    std::vector<std::unique_ptr<Value>> values;
    auto expression = detector.predicates[0]->test == Predicate::Expression;
    if (expression)
    {
        auto &predicate = *detector.predicates[0];
        auto length = static_cast<int>(m_tokens[at].text.size());
        if (length < predicate.shortest || (predicate.longest && length > predicate.longest))
        {
            return nullptr;
        }
    }
    double score = 0;
    if (expression)
    {
        score = Score(detector, at, nullptr, false, {}, nullptr);
        if (score <= Tiny)
        {
            return nullptr;
        }
    }
    if (!Fits(detector, at, values))
    {
        return nullptr;
    }
    if (!expression)
    {
        score = Score(detector, at, nullptr, false, {}, nullptr);
        if (score <= Tiny)
        {
            return nullptr;
        }
    }

    auto &entity = m_entities.emplace_back();
    entity.id = static_cast<int>(m_entities.size());
    entity.at = at;
    entity.first = &m_tokens[at];
    entity.last = entity.first;
    for (auto value = values.rbegin(); value != values.rend(); value++)
    {
        if (*value)
        {
            //
            // The last token of an entity is the longest one that ends with it.
            //
            auto from = (*value)->tokens.back();
            auto last = at;
            for (int i = at; i < Count(); i++)
            {
                if (m_tokens[i].End() > from->End())
                {
                    if (m_tokens[i].start > from->start)
                    {
                        break;
                    }
                }
                else
                {
                    last = i;
                }
            }
            entity.last = &m_tokens[last];
            break;
        }
    }
    entity.detector = &detector;
    entity.values = std::move(values);
    entity.score = Total(&entity, score);
    return &entity;
}

Entity *
Matcher::Make(Detector const &detector,
              int at,
              Parts const &parts)
{
    auto score = Score(detector, at, nullptr, false, parts, nullptr);
    if (score <= 0)
    {
        return nullptr;
    }
    auto &entity = m_entities.emplace_back();
    entity.id = static_cast<int>(m_entities.size());
    entity.at = at;
    entity.first = parts[0] ? parts[0]->first : &m_tokens[at];
    entity.last = nullptr;
    entity.detector = &detector;
    entity.parts = parts;
    for (auto part : parts)
    {
        entity.last = part ? part->last : entity.last;
    }
    entity.score = Total(&entity, score);
    for (auto part : parts)
    {
        if (part)
        {
            part->parents.push_back(&entity);
            Update(part, false);
        }
    }
    entity.score = Total(&entity, score);
    return &entity;
}

/*++

Routine Description:

    Whether a detector may find something better than what is at a token already.

--*/

bool
Matcher::Worth(Detector const &detector,
               int at) const
{
    auto here = m_here[at].find(detector.rule->type);
    if (here == m_here[at].end())
    {
        return true;
    }
    auto &old = *here->second->detector;
    if (old.index == detector.index || Above(old.rule->base, detector.rule->base))
    {
        return false;
    }
    if ((detector.rule->flags & RuleManyWordsFirst) && !Above(detector.rule->base, old.rule->base))
    {
        auto words = [](Detector const &of)
        {
            size_t count = 0;
            for (auto predicate : of.predicates)
            {
                count += predicate->Optional() ? 0 : predicate->words.size();
            }
            return count;
        };
        return words(detector) >= words(old);
    }
    return true;
}

/*++

Routine Description:

    The part of the text in which the neighbours of an entity must be.

--*/

bool
Matcher::FindPart(Detector const &detector,
                  Parts const &parts,
                  int &from,
                  int &to)
{
    for (size_t i = 0; i < parts.size(); i++)
    {
        if (!(detector.predicates[i]->flags & 0xF0))
        {
            continue;
        }
        auto part = parts[i];
        if (!part)
        {
            return false;
        }
        if (part->near_.empty())
        {
            Update(part, true);
        }
        auto &value = part->Of().value;
        Range range = {};
        if (value.size() < 2 || !m_values.GetRange(part, value.substr(1, value.size() - 2), range))
        {
            return false;
        }
        from = range.from;
        to = range.to;
        auto isWord = [this](int at) { return (m_tokens[at].types & 6) != 0; };
        if (detector.rule->flags & RulePartStartsAtWord)
        {
            while (from < (std::min)(to, Count()) && !isWord(from))
            {
                from++;
            }
        }
        if (from >= Count() || from > to)
        {
            return false;
        }
        to = (std::min)(to, Count() - 1);
        if (detector.rule->flags & RulePartEndsAtWord)
        {
            while (to >= from && !isWord(to))
            {
                to--;
            }
        }
        return from <= to;
    }
    return false;
}

bool
Matcher::IsNear(Neighbour const &near_,
                int first,
                int partFrom,
                int partTo,
                bool inPart,
                Entity *entity,
                bool keep)
{
    auto all = m_byType.find(near_.type);
    if (all == m_byType.end())
    {
        return false;
    }
    auto ofPart = (near_.flags & NearInPart) != 0;
    auto start = ofPart ? partFrom : first;
    auto end = ofPart ? partTo : first;
    auto from = near_.from + (near_.from > 0 ? end : start);
    auto to = near_.to + (near_.to < 0 ? start : end);
    auto found = false;
    for (auto other : all->second)
    {
        auto one = other->first->group, two = other->last->group;
        if ((inPart && !ofPart && (one < partFrom || two > partTo)) ||
            ((near_.flags & NearStartsInside) && one < from) ||
            ((near_.flags & NearEndsInside) && two > to) || one > to || from > two ||
            other == entity)
        {
            continue;
        }
        found = true;
        if (!keep)
        {
            break;
        }
        entity->near_[near_.index].push_back(other);
    }
    return found;
}

double
Matcher::Score(Feature const &feature,
               int first,
               int partFrom,
               int partTo,
               bool inPart,
               Entity *entity,
               bool keep)
{
    auto sum = (feature.flags & 8) != 0;
    double score = 0, open = feature.weight;
    for (auto &near_ : feature.neighbours)
    {
        auto add = IsNear(near_, first, partFrom, partTo, inPart, entity, keep) ? near_.present
                                                                               : near_.absent;
        score += add;
        open -= add > 0 ? add : 0;
        if (sum && Above(feature.least, open + score))
        {
            return -1;
        }
    }
    return sum ? score : 1 / (exp(-(score + feature.offset) * feature.factor) + 1);
}

/*++

Routine Description:

    The score of an entity from what is near it. keep remembers that in the entity.

--*/

double
Matcher::Score(Detector const &detector,
               int at,
               Entity *entity,
               bool keep,
               Parts const &parts,
               std::vector<double> *scores)
{
    auto &rule = *detector.rule;
    if (rule.features.empty())
    {
        return tanh(rule.base);
    }
    int first = m_tokens[at].group, from = 0, to = 0;
    auto inPart = (rule.flags & RuleInPart) != 0;
    if (inPart)
    {
        if (!FindPart(detector, parts, from, to))
        {
            return -1;
        }
        first = m_tokens[(std::min)((std::max)(at, from), to)].group;
        from = m_tokens[from].group;
        to = m_tokens[to].group;
    }
    keep = keep && entity;
    if (keep)
    {
        size_t count = 0;
        for (auto &feature : rule.features)
        {
            for (auto &near_ : feature.neighbours)
            {
                count = (std::max)(count, static_cast<size_t>(near_.index) + 1);
            }
        }
        entity->near_.resize((std::max)(count, entity->near_.size()));
    }
    if (scores)
    {
        scores->clear();
    }

    double sum = 0;
    for (auto &feature : rule.features)
    {
        auto score = Score(feature, first, from, to, inPart, entity, keep);
        if (Above(feature.least, score))
        {
            return -1;
        }
        sum += score;
        if (keep && scores)
        {
            scores->push_back(score);
        }
    }
    sum = floor(sum * 100000 + 0.5) / 100000;
    if (sum < 0)
    {
        return -1;
    }
    auto score = tanh(sum * 0.1 / (sum >= Tiny ? 2 : 1) + rule.base);
    return score > Tiny ? score : 0;
}

/*++

Routine Description:

    Good parts and a good whole make the score of an entity better.

--*/

double
Matcher::Total(Entity *entity,
               double score)
{
    if (!entity->parts.empty())
    {
        double sum = 0;
        int count = 0;
        for (size_t i = 0; i < entity->parts.size(); i++)
        {
            if (entity->parts[i])
            {
                sum += entity->parts[i]->score;
                count++;
            }
            else if (!entity->detector->predicates[i]->Optional())
            {
                return 0;
            }
        }
        if (sum <= Tiny)
        {
            return 0;
        }
        score += sum * 0.1 / (count + 1);
    }
    double best = 0;
    for (auto parent : entity->parents)
    {
        best = (std::max)(best, parent->Of().base);
    }
    score += best * 0.1;
    return score <= Tiny ? 0 : (std::min)(score, 1.0);
}

void
Matcher::Update(Entity *entity,
                bool keep)
{
    for (size_t i = 0; i < entity->parts.size(); i++)
    {
        if (!entity->parts[i] && !entity->detector->predicates[i]->Optional())
        {
            entity->score = 0;
            return;
        }
    }
    if (keep)
    {
        for (auto &near_ : entity->near_)
        {
            near_.clear();
        }
        entity->range.reset();
    }
    entity->score = Total(entity, Score(*entity->detector, entity->at, entity, keep,
                                        entity->parts, &entity->featureScores));
}

bool
Matcher::HasValue(Entity *entity)
{
    auto type = m_model.types.find(entity->Of().type);
    if (type == m_model.types.end() || type->second.valueType != L"DateTime")
    {
        return true;
    }
    Update(entity, true);
    std::wstring value;
    SYSTEMTIME time;
    return m_values.Get(entity, L"", value) && Evaluator::Parse(value, time);
}

/*++

Routine Description:

    Of some types only the best of overlapping entities stays.

--*/

bool
Matcher::Beats(Entity *entity)
{
    auto type = m_model.types.find(entity->Of().type);
    auto all = m_byType.find(entity->Of().type);
    if (type == m_model.types.end() || !type->second.exclusive || all == m_byType.end())
    {
        return true;
    }
    auto sorted = !m_unsorted.count(entity->Of().type);
    Parts beaten;
    for (auto other : all->second)
    {
        if (!Overlap(entity, other))
        {
            if (sorted && other->at >= entity->at && other->first->start >= entity->first->start)
            {
                break;
            }
            continue;
        }
        if (Above(other->score, entity->score))
        {
            return false;
        }
        if (!Above(entity->score, other->score) &&
            other->first->start == entity->first->start && other->Length() >= entity->Length())
        {
            return false;
        }
        beaten.push_back(other);
    }
    for (auto other : beaten)
    {
        if (Better(entity, other))
        {
            Remove(other, entity, true);
        }
    }
    return true;
}

void
Matcher::Offer(Entity *entity)
{
    if (HasValue(entity) && Beats(entity))
    {
        Mark(entity);
        Add(entity);
        m_more = true;
    }
    else
    {
        Remove(entity, nullptr, false);
    }
}

void
Matcher::Add(Entity *entity)
{
    auto type = entity->Of().type;
    auto &all = m_byType[type];
    if (!all.empty() && all.back()->at > entity->at)
    {
        m_unsorted.insert(type);
    }
    all.push_back(entity);
    m_here[entity->at].emplace(type, entity);
}

/*++

Routine Description:

    Marks the tokens where something could be found now because of an entity.

--*/

void
Matcher::Mark(Entity *entity)
{
    auto groups = entity->Groups();
    m_changed[entity->at] = (std::max)(m_changed[entity->at], groups);
    auto reach = m_model.reach.find(entity->Of().type);
    if (reach == m_model.reach.end())
    {
        return;
    }
    for (auto &window : reach->second)
    {
        auto from = (std::max)(0, m_tokens[entity->at].group + window.from);
        auto token = std::lower_bound(m_tokens.begin(), m_tokens.end(), from,
                                      [](Token const &a, int group) { return a.group < group; });
        if (token != m_tokens.end())
        {
            auto &changed = m_changed[token - m_tokens.begin()];
            changed = (std::max)(changed, groups + window.to);
        }
    }
}

void
Matcher::Spread(bool clear)
{
    int left = 0, group = 0;
    for (int i = 0; i < Count(); i++)
    {
        left = (std::max)(left, m_changed[i]);
        if (clear || !m_dirty[i])
        {
            m_dirty[i] = left > 0;
        }
        if (clear)
        {
            m_changed[i] = 0;
        }
        if (group < m_tokens[i].group)
        {
            group = m_tokens[i].group;
            left--;
        }
    }
}

void
Matcher::MoveEnd(Entity *entity)
{
    for (auto part : entity->parts)
    {
        entity->last = part ? part->last : entity->last;
    }
    for (auto parent : entity->parents)
    {
        MoveEnd(parent);
    }
}

void
Matcher::MoveStart(Entity *entity,
                   int at)
{
    if (entity->parts.empty() || !entity->parts[0])
    {
        return;
    }
    entity->first = entity->parts[0]->first;
    if (at == entity->at)
    {
        return;
    }
    auto type = entity->Of().type;
    m_here[entity->at].erase(type);
    entity->at = at;
    m_unsorted.insert(type);
    auto &here = m_here[at][type];
    if (!here)
    {
        here = entity;
    }
    else if (Better(entity, here))
    {
        m_leaving[here->id] = here;
        here = entity;
    }
    else
    {
        m_leaving[entity->id] = entity;
    }
    for (auto parent : entity->parents)
    {
        MoveStart(parent, at);
    }
}

/*++

Routine Description:

    Takes an entity out of everything it is a part of, or puts another in its place.

--*/

void
Matcher::Remove(Entity *old,
                Entity *with,
                bool known)
{
    auto parents = old->parents;
    for (auto parent : parents)
    {
        auto found = false, first = true, last = false;
        for (auto &part : parent->parts)
        {
            if (!found && part == old)
            {
                part = with;
                found = last = true;
            }
            else if (part)
            {
                first = first && found;
                last = false;
            }
        }
        if (!found)
        {
            continue;
        }
        if (last)
        {
            MoveEnd(parent);
        }
        if (first && with)
        {
            MoveStart(parent, with->at);
        }
        if (!with && !m_leaving.count(parent->id))
        {
            Update(parent, false);
            if (parent->score <= LeastScore)
            {
                Mark(parent);
                Remove(parent, nullptr, true);
            }
        }
    }
    if (with)
    {
        with->parents.insert(with->parents.end(), parents.begin(), parents.end());
    }
    if (known)
    {
        auto type = old->Of().type;
        auto &all = m_byType[type];
        all.erase(std::remove(all.begin(), all.end(), old), all.end());
        auto here = m_here[old->at].find(type);
        if (here != m_here[old->at].end() && here->second == old)
        {
            m_here[old->at].erase(here);
        }
    }
    for (auto part : old->parts)
    {
        if (part)
        {
            part->parents.erase(std::remove(part->parents.begin(), part->parents.end(), old),
                                part->parents.end());
        }
    }
    old->parts.clear();
    old->near_.clear();
    old->parents.clear();
    old->values.clear();
}

void
Matcher::AddMark(int type,
                 int at)
{
    if (!m_model.reach.count(type))
    {
        return;
    }
    auto &rule = m_markRules.emplace_back();
    rule.type = type;
    rule.flags = 0x51;
    rule.base = 1;
    rule.value = L"{0}";
    auto &detector = m_marks.emplace_back();
    detector.index = static_cast<int>(m_model.detectors.size());
    detector.rule = &rule;

    auto &entity = m_entities.emplace_back();
    entity.id = static_cast<int>(m_entities.size());
    entity.at = at;
    entity.first = entity.last = &m_tokens[at];
    entity.detector = &detector;
    entity.score = tanh(rule.base);
    entity.values.push_back(std::make_unique<Value>());
    entity.values[0]->tokens.push_back(entity.first);
    Add(&entity);
}

/*++

Routine Description:

    The model can ask whether something is at the start or end of a line.

--*/

void
Matcher::AddLines()
{
    if (m_tokens.empty())
    {
        return;
    }
    AddMark(TypeTextStart, 0);
    AddMark(TypeTextEnd, Count() - 1);
    auto starts = true;
    for (int at = 0; at < Count(); at++)
    {
        if (starts)
        {
            AddMark(TypeLineStart, at);
        }
        starts = (m_tokens[at].types & TokenEndOfLine) != 0;
        if (starts)
        {
            AddMark(TypeLineEnd, at);
        }
    }
}

void
Matcher::FromTokens(int round)
{
    auto stage = static_cast<size_t>((std::min)(round, 2));
    for (int at = 0; at < Count(); at++)
    {
        if (round && !m_dirty[at])
        {
            continue;
        }
        std::vector<int> candidates;
        auto &token = m_tokens[at];
        for (int type = 1; type <= token.types; type *= 2)
        {
            if (!(token.types & type))
            {
                continue;
            }
            auto &words = m_model.byWord.at(stage);
            auto ofType = words.find(type);
            if (ofType != words.end())
            {
                auto word = ofType->second.find(token.text);
                if (word != ofType->second.end())
                {
                    candidates.insert(candidates.end(), word->second.begin(), word->second.end());
                }
            }
            auto &tokens = m_model.byToken.at(stage);
            auto any = tokens.find(type);
            if (any != tokens.end())
            {
                candidates.insert(candidates.end(), any->second.begin(), any->second.end());
            }
        }
        for (auto index : candidates)
        {
            auto &detector = m_model.detectors.at(static_cast<size_t>(index));
            if (Worth(detector, at))
            {
                if (auto entity = Make(detector, at))
                {
                    Offer(entity);
                }
            }
        }
    }
}

void
Matcher::FromEntities()
{
    Parts parts;
    for (int at = 0; at < Count(); at++)
    {
        if (!m_dirty[at])
        {
            continue;
        }
        auto here = m_here[at];
        for (auto &[type, entity] : here)
        {
            auto detectors = m_model.byEntity.find(type);
            if (fabs(entity->score) <= Tiny || detectors == m_model.byEntity.end())
            {
                continue;
            }
            for (auto index : detectors->second)
            {
                auto &detector = m_model.detectors.at(static_cast<size_t>(index));
                if (Worth(detector, at) && Fits(detector, at, entity, parts))
                {
                    if (auto made = Make(detector, at, parts))
                    {
                        Offer(made);
                    }
                }
            }
        }
    }
}

void
Matcher::Rescore()
{
    for (int round = 0; round < 5; round++)
    {
        for (int at = 0; at < Count(); at++)
        {
            if (!m_dirty[at])
            {
                continue;
            }
            auto here = m_here[at];
            for (auto &[type, entity] : here)
            {
                Update(entity, entity->range != nullptr);
                if (entity->score <= LeastScore)
                {
                    m_leaving[entity->id] = entity;
                }
            }
        }
        if (m_leaving.empty())
        {
            break;
        }
        m_more = true;
        auto leaving = m_leaving;
        for (auto &[id, entity] : leaving)
        {
            Mark(entity);
            Remove(entity, nullptr, true);
        }
        m_leaving.clear();
    }
}

/*++

Routine Description:

    The entity of a type near a result, for example the place of an event.

--*/

Entity *
Matcher::Find(Entity *from,
              std::wstring const &type) const
{
    for (auto part : from->parts)
    {
        if (part)
        {
            auto of = m_model.types.find(part->Of().type);
            if (of != m_model.types.end() && of->second.name == type)
            {
                return part;
            }
            if (auto found = Find(part, type))
            {
                return found;
            }
        }
    }
    for (auto &feature : from->Of().features)
    {
        for (auto &near_ : feature.neighbours)
        {
            auto of = m_model.types.find(near_.type);
            if (of != m_model.types.end() && of->second.name == type)
            {
                if (auto found = Evaluator::Nearest(from, near_.index))
                {
                    return found;
                }
            }
        }
    }
    return nullptr;
}

/*++

Routine Description:

    The text and the place of a result. A template from one entity to another gives a longer one.

--*/

void
Matcher::SetPlace(Entity *entity,
                  Found &found)
{
    m_values.Get(entity, L"", found.value);
    auto &range = entity->range;
    found.from = static_cast<size_t>(range ? range->start : entity->first->start);
    found.length = static_cast<size_t>(range ? range->length : entity->Length());
}

std::vector<Found>
Matcher::Run()
{
    AddLines();
    m_more = true;
    for (int round = 0; round < m_model.rounds && m_more; round++)
    {
        m_more = false;
        FromTokens(round);
        Spread(false);
        FromEntities();
        Rescore();
        Spread(true);
    }

if(getenv("DBGE"))for(auto&[t,all]:m_byType)if(t>=0)for(auto e:all){auto&n=m_model.types.at(t).name;std::wstring v;m_values.Get(e,L"",v);fwprintf(stderr,L"  %ls at %d '%.*ls' det %d score %f = %ls\n",n.c_str(),e->at,e->Length(),m_text.c_str()+e->first->start,e->detector->index,e->score,v.c_str());} //DBG
    std::vector<Entity *> results;
    for (auto &[type, all] : m_byType)
    {
        for (auto entity : all)
        {
            Update(entity, true);
        }
    }
    for (auto type : m_model.results)
    {
        auto &all = m_byType[type];
        results.insert(results.end(), all.begin(), all.end());
    }
    std::stable_sort(results.begin(), results.end(),
                     [](Entity *a, Entity *b) { return a->first->start < b->first->start; });

    std::vector<Found> found;
    for (auto entity : results)
    {
        Found one = {m_model.kind};
        SetPlace(entity, one);
        if (m_model.kind == Kind::Event)
        {
            auto time = Find(entity, L"DateTime");
            if (!time || !m_values.Get(time, L"", one.start))
            {
                continue;
            }
            if (auto subject = Find(entity, L"Subject"))
            {
                m_values.Get(subject, L"", one.subject);
            }
            if (auto place = Find(entity, L"Location"))
            {
                m_values.Get(place, L"", one.location);
            }
        }
        else if (m_model.kind == Kind::Address)
        {
            if (auto whole = Find(entity, L"RawFullAddress"))
            {
                SetPlace(whole, one);
            }
        }
        found.push_back(std::move(one));
    }
    return found;
}
} // namespace

std::vector<Found>
Match(Model const &model,
      std::wstring const &text,
      SYSTEMTIME const &now)
{
    return Matcher(model, text, now).Run();
}
} // namespace Recognizer
