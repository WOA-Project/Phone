/*++

Module Name:

    RecognizerModel.h

Abstract:

    The contents of a model file and the parts of the recognizer that work with it.

Environment:

    Any program, plain C++

--*/

#pragma once
#include "Recognizer.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <regex>
#include <set>

namespace Recognizer
{
//
// What a token is. A token can be several of these at once.
//
constexpr int TokenRaw = 1;
constexpr int TokenTrimmed = 2;
constexpr int TokenSplit = 4;
constexpr int TokenPunctuation = 8;
constexpr int TokenEndOfLine = 16;

struct Pattern
{
    std::wstring text;
    bool anyCase = false;
    mutable std::unique_ptr<std::wregex> compiled;

    std::wregex const &Get() const;
    bool Matches(std::wstring const &whole) const;
};

struct Splitter
{
    int type;
    int baseType;
    bool replaces;
    bool nested;
    Pattern filter;
    Pattern split;
    int shortest;
    int longest;
};

struct EntityType
{
    std::wstring name;
    std::wstring valueType;
    bool exclusive; // only the best of overlapping ones stays
};

struct Predicate
{
    enum Test
    {
        Words = 3,
        Entity = 4,
        Expression = 5
    };

    Test test;
    bool exactCase = false;
    std::vector<std::wstring> words;
    int flags = 0;
    int entity = 0;
    int shortest = 0;
    int longest = 0;
    Pattern pattern;

    bool
    Optional() const
    {
        return (flags & 4) != 0;
    }

    int
    TokenTypes() const
    {
        return flags >> 10;
    }
};

//
// How much it counts that another entity is near.
//
struct Neighbour
{
    int type;
    int index;
    int from;
    int to;
    double present;
    double absent;
    int flags;
};

struct Feature
{
    double weight;
    int flags;
    double factor = 1;
    double offset = 0;
    double least = 0;
    std::vector<Neighbour> neighbours;
};

struct Rule
{
    int type;
    int flags;
    double base;
    std::wstring value;
    std::vector<Feature> features;
    std::vector<std::wstring> constants;
};

struct Detector
{
    int index;
    std::vector<Predicate const *> predicates;
    Rule const *rule;
};

struct Window
{
    int from;
    int to;
};

struct NoCase
{
    bool operator()(std::wstring const &a,
                    std::wstring const &b) const;
};

struct Model
{
    Kind kind;
    int tokenTypes;
    int rounds;
    std::map<int, EntityType> types;
    std::vector<std::pair<int, Splitter>> splitters;
    std::vector<int> results;
    std::deque<Predicate> predicates;
    std::deque<Rule> rules;
    std::vector<Detector> detectors;
    std::map<int, std::vector<int>> byEntity;
    std::vector<std::map<int, std::map<std::wstring, std::vector<int>, NoCase>>> byWord;
    std::vector<std::map<int, std::vector<int>>> byToken;
    std::map<int, std::vector<Window>> reach;

    static std::unique_ptr<Model> Open(std::wstring const &path,
                                       Kind kind);
};

struct Token
{
    int start;
    int group; // tokens with the same start have the same group
    std::wstring text;
    int types;

    int
    End() const
    {
        return start + static_cast<int>(text.size());
    }
};

std::vector<Token>
Tokenize(Model const &model,
         std::wstring const &text);

struct Value
{
    std::vector<Token const *> tokens;
    int flags = 0;

    std::wstring Text() const;
};

struct Range
{
    int start;
    int length;
    int from;
    int to;
};

struct Entity
{
    int id;
    int at; // index of the first token
    Token const *first;
    Token const *last;
    Detector const *detector;
    double score = 0;
    std::vector<std::unique_ptr<Value>> values;
    std::vector<Entity *> parts;
    std::vector<Entity *> parents;
    std::vector<std::vector<Entity *>> near_;
    std::vector<double> featureScores;
    std::unique_ptr<Range> range;

    Rule const &
    Of() const
    {
        return *detector->rule;
    }

    bool
    Compound() const
    {
        return (Of().flags & 2) != 0;
    }

    int
    Length() const
    {
        return first && last ? (std::max)(first->End(), last->End()) - first->start : 0;
    }

    int
    Groups() const
    {
        return last->group - first->group + 1;
    }
};

//
// Turns an entity into its text or date with the template of its rule.
//
class Evaluator
{
  public:
    Evaluator(Model const &model,
              std::wstring const &text,
              SYSTEMTIME const &now);

    bool Get(Entity *entity,
             std::wstring const &with,
             std::wstring &value);
    bool GetRange(Entity *entity,
                  std::wstring const &key,
                  Range &range);
    static bool Parse(std::wstring const &text,
                      SYSTEMTIME &time);
    static Entity *Nearest(Entity *entity,
                           size_t which);

  private:
    //
    // What a part of a template gave: its text, the type of the text and where it came from.
    //
    struct Part
    {
        std::wstring text;
        std::wstring type;
        Entity *source = nullptr;
    };

    bool Evaluate(Entity *entity,
                  std::wstring const &with,
                  Part &part);
    bool Translate(Entity *entity,
                   std::wstring const &with,
                   size_t &at,
                   Part &part);
    bool Key(Entity *entity,
             std::wstring const &key,
             size_t at,
             Part &part);
    bool Simple(Entity *entity,
                std::wstring const &key,
                bool value,
                Part &part);
    bool Numbered(Entity *entity,
                  int number,
                  Part &part);
    bool Calculate(Entity *entity,
                   std::wstring const &key,
                   size_t at,
                   Part &part);
    bool Relative(Entity *entity,
                  std::wstring const &name,
                  std::wstring &value);
    bool Format(Entity *entity,
                std::wstring const &value,
                std::wstring const &type,
                std::wstring const &format,
                std::wstring &result);
    std::wstring TypeOf(Entity *entity) const;
    std::wstring Own(Entity *entity) const;

    Model const &m_model;
    std::wstring const &m_text;
    SYSTEMTIME m_now;
    std::map<std::wstring, std::wstring> m_names;
    std::set<Entity *> m_busy;
};

constexpr double Tiny = 0.00001;

bool
Above(double a,
      double b);

std::vector<Found>
Match(Model const &model,
      std::wstring const &text,
      SYSTEMTIME const &now);
} // namespace Recognizer
