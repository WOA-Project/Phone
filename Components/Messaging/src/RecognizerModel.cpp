/*++

Module Name:

    RecognizerModel.cpp

Abstract:

    Reads the model files. Behind a few words about the model the rest is packed with LZMA.

Environment:

    Any program, plain C++

--*/

#include "RecognizerModel.h"
#include <stdexcept>

namespace Recognizer
{
namespace
{
using Bytes = std::vector<unsigned char>;

//
// Numbers of 7 bits a byte, texts with their length in bytes before them.
//
class Stream
{
  public:
    Stream(Bytes const &bytes) : m_bytes(bytes)
    {
    }

    unsigned char
    Byte()
    {
        if (m_at >= m_bytes.size())
        {
            throw std::out_of_range("model");
        }
        return m_bytes[m_at++];
    }

    int
    Number()
    {
        unsigned value = 0;
        for (int shift = 0; shift < 35; shift += 7)
        {
            auto byte = Byte();
            value |= static_cast<unsigned>(byte & 0x7F) << shift;
            if (byte < 0x80)
            {
                break;
            }
        }
        return static_cast<int>(value);
    }

    int
    Count()
    {
        auto count = Number();
        if (count < 0 || static_cast<size_t>(count) > m_bytes.size())
        {
            throw std::out_of_range("model");
        }
        return count;
    }

    int
    Short()
    {
        auto low = Byte();
        return low | Byte() << 8;
    }

    int
    Long()
    {
        auto low = Short();
        return low | Short() << 16;
    }

    double
    Real()
    {
        double value;
        unsigned char bytes[sizeof(value)];
        for (auto &byte : bytes)
        {
            byte = Byte();
        }
        memcpy(&value, bytes, sizeof(value));
        return value;
    }

    std::wstring
    String()
    {
        std::wstring text(Count() / 2, L' ');
        for (auto &letter : text)
        {
            letter = static_cast<wchar_t>(Short());
        }
        return text;
    }

    size_t
    At() const
    {
        return m_at;
    }

  private:
    Bytes const &m_bytes;
    size_t m_at = 0;
};

//
// The decoder of the LZMA format.
//
class Unpacker
{
  public:
    Unpacker(Bytes const &from,
             size_t at)
        : m_from(from),
          m_at(at)
    {
    }

    Bytes
    Run();

  private:
    using Chance = unsigned short;
    static constexpr Chance Even = 1024;

    struct Tree
    {
        std::vector<Chance> chances;
        int bits;

        explicit Tree(int count)
            : chances(size_t{1} << count,
                      Even),
              bits(count)
        {
        }
    };

    struct Lengths
    {
        Chance choice[2] = {Even, Even};
        std::vector<Tree> low = std::vector<Tree>(16, Tree(3));
        std::vector<Tree> middle = std::vector<Tree>(16, Tree(3));
        Tree high{8};
    };

    unsigned char
    Next()
    {
        if (m_at >= m_from.size())
        {
            throw std::out_of_range("model");
        }
        return m_from[m_at++];
    }

    void
    Refill()
    {
        if (m_range < 1u << 24)
        {
            m_range <<= 8;
            m_code = m_code << 8 | Next();
        }
    }

    int
    Bit(Chance &chance)
    {
        auto bound = (m_range >> 11) * chance;
        int bit = m_code >= bound;
        if (bit)
        {
            m_code -= bound;
            m_range -= bound;
            chance = static_cast<Chance>(chance - (chance >> 5));
        }
        else
        {
            m_range = bound;
            chance = static_cast<Chance>(chance + ((2048 - chance) >> 5));
        }
        Refill();
        return bit;
    }

    unsigned
    Plain(int count)
    {
        unsigned value = 0;
        while (count--)
        {
            m_range >>= 1;
            unsigned bit = m_code >= m_range;
            m_code -= bit ? m_range : 0;
            value = value << 1 | bit;
            Refill();
        }
        return value;
    }

    unsigned
    Get(Tree &tree)
    {
        unsigned node = 1;
        for (int i = 0; i < tree.bits; i++)
        {
            node = node << 1 | Bit(tree.chances[node]);
        }
        return node - (1u << tree.bits);
    }

    unsigned
    Backwards(Chance *chances,
              int bits)
    {
        unsigned node = 1, value = 0;
        for (int i = 0; i < bits; i++)
        {
            auto bit = Bit(chances[node]);
            node = node << 1 | bit;
            value |= static_cast<unsigned>(bit) << i;
        }
        return value;
    }

    unsigned
    Length(Lengths &lengths,
           unsigned place)
    {
        if (!Bit(lengths.choice[0]))
        {
            return Get(lengths.low[place]);
        }
        if (!Bit(lengths.choice[1]))
        {
            return 8 + Get(lengths.middle[place]);
        }
        return 16 + Get(lengths.high);
    }

    Bytes const &m_from;
    size_t m_at;
    unsigned m_range = 0xFFFFFFFF;
    unsigned m_code = 0;
};

Bytes
Unpacker::Run()
{
    constexpr size_t Largest = 64 << 20;
    unsigned kind = Next();
    int literalBits = kind % 9, literalPlaceBits = kind / 9 % 5, placeBits = kind / 45;
    m_at += 4;
    unsigned long long size = 0;
    for (int i = 0; i < 8; i++)
    {
        size |= static_cast<unsigned long long>(Next()) << i * 8;
    }
    if (kind >= 225 || size > Largest)
    {
        throw std::out_of_range("model");
    }
    Next();
    for (int i = 0; i < 4; i++)
    {
        m_code = m_code << 8 | Next();
    }

    std::vector<Chance> literals(size_t{0x300} << (literalBits + literalPlaceBits), Even);
    std::vector<Chance> match(12 * 16, Even), again(12, Even), again0(12, Even), again1(12, Even),
        again2(12, Even), again0Long(12 * 16, Even), special(128, Even);
    std::vector<Tree> slots(4, Tree(6));
    Tree align(4);
    Lengths lengths, againLengths;
    unsigned last[4] = {};
    unsigned state = 0;
    Bytes to;
    to.reserve(static_cast<size_t>(size));

    while (to.size() < size)
    {
        unsigned place = to.size() & ((1u << placeBits) - 1);
        if (!Bit(match[state * 16 + place]))
        {
            unsigned before = to.empty() ? 0 : to.back();
            auto group = ((to.size() & ((1u << literalPlaceBits) - 1)) << literalBits) +
                         (before >> (8 - literalBits));
            auto chances = &literals[0x300 * group];
            unsigned node = 1;
            if (state >= 7)
            {
                unsigned expected = to.at(to.size() - last[0] - 1);
                while (node < 0x100)
                {
                    unsigned wanted = expected >> 7 & 1;
                    expected <<= 1;
                    unsigned bit = Bit(chances[((1 + wanted) << 8) + node]);
                    node = node << 1 | bit;
                    if (bit != wanted)
                    {
                        break;
                    }
                }
            }
            while (node < 0x100)
            {
                node = node << 1 | Bit(chances[node]);
            }
            to.push_back(static_cast<unsigned char>(node));
            state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
            continue;
        }

        unsigned length;
        if (Bit(again[state]))
        {
            if (!Bit(again0[state]))
            {
                if (!Bit(again0Long[state * 16 + place]))
                {
                    state = state < 7 ? 9 : 11;
                    to.push_back(to.at(to.size() - last[0] - 1));
                    continue;
                }
            }
            else
            {
                int which = !Bit(again1[state]) ? 1 : !Bit(again2[state]) ? 2 : 3;
                auto distance = last[which];
                for (; which; which--)
                {
                    last[which] = last[which - 1];
                }
                last[0] = distance;
            }
            length = Length(againLengths, place);
            state = state < 7 ? 8 : 11;
        }
        else
        {
            last[3] = last[2];
            last[2] = last[1];
            last[1] = last[0];
            length = Length(lengths, place);
            auto slot = Get(slots[length < 3 ? length : 3]);
            if (slot < 4)
            {
                last[0] = slot;
            }
            else
            {
                int bits = static_cast<int>(slot >> 1) - 1;
                last[0] = (2 | (slot & 1)) << bits;
                if (slot < 14)
                {
                    last[0] += Backwards(&special[last[0] - slot], bits);
                }
                else
                {
                    last[0] += Plain(bits - 4) << 4;
                    last[0] += Backwards(align.chances.data(), 4);
                }
            }
            state = state < 7 ? 7 : 10;
        }
        for (length += 2; length && to.size() < size; length--)
        {
            to.push_back(to.at(to.size() - last[0] - 1));
        }
    }
    return to;
}

Bytes
ReadFile(std::wstring const &path)
{
    Bytes bytes;
    auto file = CreateFile2(path.c_str(), GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        return bytes;
    }
    unsigned char part[0x4000];
    DWORD count;
    while (::ReadFile(file, part, sizeof(part), &count, nullptr) && count)
    {
        bytes.insert(bytes.end(), part, part + count);
    }
    CloseHandle(file);
    return bytes;
}

//
// Fills a model from the unpacked part of its file.
//
class Loader
{
  public:
    Loader(Bytes const &bytes,
           Model &model)
        : m_from(bytes),
          m_model(model)
    {
    }

    void
    Run();

  private:
    std::wstring const &
    Known()
    {
        return m_texts.at(static_cast<size_t>(m_from.Number()));
    }

    std::vector<int>
    Numbers()
    {
        std::vector<int> numbers(m_from.Count());
        for (auto &number : numbers)
        {
            number = m_from.Number();
        }
        return numbers;
    }

    Splitter
    ReadSplitter();
    void
    ReadPredicates();
    void
    ReadRules();
    Feature
    ReadFeature();
    void
    ReadDetectors();

    Stream m_from;
    Model &m_model;
    std::vector<std::wstring> m_texts;
};

Splitter
Loader::ReadSplitter()
{
    Splitter splitter;
    Known();
    splitter.type = m_from.Number();
    Known();
    splitter.baseType = m_from.Number();
    splitter.replaces = m_from.Byte() != 0;
    splitter.nested = m_from.Byte() != 0;
    splitter.filter.text = m_from.String();
    splitter.split.text = m_from.String();
    m_from.String();
    m_from.Byte();
    splitter.shortest = m_from.Short();
    splitter.longest = m_from.Short();
    return splitter;
}

void
Loader::ReadPredicates()
{
    struct Words
    {
        std::vector<int> texts;
        int flags;
    };

    std::vector<Words> all(m_from.Count());
    for (auto &words : all)
    {
        words.texts = Numbers();
        words.flags = m_from.Number();
    }
    m_model.results = Numbers();
    for (int left = m_from.Count(); left; left--)
    {
        auto &words = all.at(static_cast<size_t>(m_from.Number()));
        auto &predicate = m_model.predicates.emplace_back();
        predicate.test = static_cast<Predicate::Test>(m_from.Byte());
        predicate.flags = words.flags;
        for (auto text : words.texts)
        {
            predicate.words.push_back(m_texts.at(static_cast<size_t>(text)));
        }
        switch (predicate.test)
        {
        case Predicate::Words:
            predicate.exactCase = m_from.Byte() != 0;
            m_from.Byte();
            break;
        case Predicate::Entity:
            predicate.entity = m_from.Number();
            break;
        case Predicate::Expression:
            predicate.shortest = m_from.Short();
            predicate.longest = m_from.Short();
            predicate.pattern.text = predicate.words.at(0);
            predicate.pattern.anyCase = (words.flags & 0x100) != 0;
            break;
        default:
            throw std::out_of_range("model");
        }
    }
}

Feature
Loader::ReadFeature()
{
    auto reach = [this]() { return static_cast<int>(static_cast<short>(m_from.Short())); };
    Feature feature;
    feature.weight = m_from.Real();
    feature.flags = m_from.Number();
    if (feature.flags & 8)
    {
        if (auto count = m_from.Count())
        {
            auto index = m_from.Short();
            for (int i = 0; i < count; i++)
            {
                Neighbour near_;
                near_.type = m_from.Number();
                near_.index = index + i;
                near_.from = reach();
                near_.to = reach();
                near_.present = m_from.Real();
                near_.absent = m_from.Real();
                near_.flags = m_from.Short();
                feature.neighbours.push_back(near_);
            }
        }
    }
    else
    {
        feature.factor = m_from.Real();
        feature.offset = m_from.Real();
        feature.least = m_from.Real();
        for (int left = m_from.Count(); left; left--)
        {
            Neighbour near_;
            near_.type = m_from.Number();
            for (int more = m_from.Count(); more; more--)
            {
                near_.index = m_from.Short();
                near_.from = reach();
                near_.to = reach();
                near_.present = m_from.Real();
                near_.absent = m_from.Real();
                near_.flags = m_from.Short();
                feature.neighbours.push_back(near_);
            }
        }
    }
    for (int left = m_from.Count(); left; left--)
    {
        m_from.Real();
        m_from.Real();
        Known();
    }
    return feature;
}

void
Loader::ReadRules()
{
    for (int left = m_from.Count(); left; left--)
    {
        auto &rule = m_model.rules.emplace_back();
        rule.type = m_from.Number();
        rule.flags = m_from.Number();
        rule.base = m_from.Real();
        auto value = m_from.Number();
        if (value >= 0)
        {
            rule.value = m_texts.at(static_cast<size_t>(value));
        }
        for (int count = m_from.Count(); count; count--)
        {
            rule.features.push_back(ReadFeature());
        }
        for (int count = m_from.Count(); count; count--)
        {
            rule.constants.push_back(Known());
        }
    }
}

void
Loader::ReadDetectors()
{
    auto count = m_from.Long();
    for (int i = 0; i < count; i++)
    {
        Detector detector;
        detector.index = i;
        for (auto predicate : Numbers())
        {
            detector.predicates.push_back(&m_model.predicates.at(static_cast<size_t>(predicate)));
        }
        detector.rule = &m_model.rules.at(static_cast<size_t>(m_from.Number()));
        m_from.Number();
        m_from.Number();
        m_model.detectors.push_back(std::move(detector));
    }
    Numbers();
    for (int left = m_from.Count(); left; left--)
    {
        auto type = m_from.Number();
        m_model.byEntity[type] = Numbers();
    }
    m_model.byWord.resize(m_from.Count());
    for (auto &round : m_model.byWord)
    {
        for (int left = m_from.Count(); left; left--)
        {
            auto &words = round[m_from.Number()];
            for (int more = m_from.Count(); more; more--)
            {
                auto &word = Known();
                words[word] = Numbers();
            }
        }
    }
    m_model.byToken.resize(m_from.Count());
    for (auto &round : m_model.byToken)
    {
        for (int left = m_from.Count(); left; left--)
        {
            auto type = m_from.Number();
            round[type] = Numbers();
        }
    }
}

void
Loader::Run()
{
    m_texts.resize(m_from.Count());
    for (auto &text : m_texts)
    {
        text = m_from.String();
    }
    for (int left = m_from.Count(); left; left--)
    {
        auto &type = m_model.types[m_from.Number()];
        type.name = Known();
        type.valueType = Known();
        m_from.Byte();
        type.exclusive = m_from.Byte() != 0;
    }
    for (int left = m_from.Count(); left; left--)
    {
        Known();
    }
    for (int left = m_from.Count(); left; left--)
    {
        m_from.Number();
        ReadSplitter();
    }
    for (int left = m_from.Count(); left; left--)
    {
        auto type = m_from.Number();
        for (int more = m_from.Count(); more; more--)
        {
            m_model.splitters.emplace_back(type, ReadSplitter());
        }
    }
    ReadPredicates();
    ReadRules();
    ReadDetectors();
    if (m_from.Count())
    {
        throw std::out_of_range("model"); // groups of results, no model has them
    }
    for (int left = m_from.Count(); left; left--)
    {
        auto &windows = m_model.reach[m_from.Number()];
        for (int more = m_from.Count(); more; more--)
        {
            auto from = static_cast<short>(m_from.Short());
            windows.push_back({from, static_cast<short>(m_from.Short())});
        }
    }
}
} // namespace

bool
NoCase::operator()(std::wstring const &a,
                   std::wstring const &b) const
{
    return CompareStringEx(LOCALE_NAME_INVARIANT, NORM_IGNORECASE, a.data(),
                           static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()),
                           nullptr, nullptr, 0) == CSTR_LESS_THAN;
}

std::wregex const &
Pattern::Get() const
{
    static std::mutex lock;
    std::lock_guard<std::mutex> hold(lock);
    if (!compiled)
    {
        auto how = std::regex_constants::ECMAScript | std::regex_constants::optimize |
                   std::regex_constants::nosubs;
        if (anyCase)
        {
            how |= std::regex_constants::icase;
        }
        compiled = std::make_unique<std::wregex>(text, how);
    }
    return *compiled;
}

bool
Pattern::Matches(std::wstring const &whole) const
{
    return std::regex_match(whole, Get());
}

std::unique_ptr<Model>
Model::Open(std::wstring const &path,
            Kind kind)
{
    auto bytes = ReadFile(path);
    if (bytes.empty())
    {
        return nullptr;
    }
    try
    {
        auto model = std::make_unique<Model>();
        model->kind = kind;

        //
        // Version, tool, number, name, one byte, language, two times.
        //
        Stream head(bytes);
        for (int i = 0; i < 4; i++)
        {
            head.String();
        }
        head.Byte();
        for (int i = 0; i < 3; i++)
        {
            head.String();
        }
        model->tokenTypes = head.Number() | TokenRaw;
        model->rounds = head.Number();
        auto body = Unpacker(bytes, head.At()).Run();
        Loader(body, *model).Run();
        return model;
    }
    catch (std::exception const &)
    {
        return nullptr;
    }
}
} // namespace Recognizer
