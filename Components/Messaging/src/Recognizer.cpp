/*++

Module Name:

    Recognizer.cpp

Abstract:

    Opens the models of a language and puts together what they find in a text.

Environment:

    Any program, plain C++

--*/

#include "RecognizerModel.h"
#include <fstream>
#include <sstream>

namespace Recognizer
{
namespace
{
std::string
ReadAll(std::wstring const &path)
{
    std::ifstream file(path, std::ios::binary);
    std::ostringstream all;
    all << file.rdbuf();
    return all.str();
}

struct Named
{
    char const *name;
    Kind kind;
};

constexpr Named Kinds[] = {
    {"Email", Kind::Email},           {"URL", Kind::Url},
    {"PostalAddress", Kind::Address}, {"PhoneNumber", Kind::Phone},
    {"CalendarEvent", Kind::Event},
};
} // namespace

Reader::Reader(std::wstring const &folder,
               std::wstring const &language)
{
    auto config = ReadAll(folder + L"\\" + language + L".Messaging.config");
    if (config.empty())
    {
        config = ReadAll(folder + L"\\generic.Messaging.config");
    }

    std::regex const entry("id=\"([^\"]*)\"\\s*entityName=\"([^\"]*)\"");
    std::map<std::string, std::string> files;
    for (std::sregex_iterator each(config.begin(), config.end(), entry), end; each != end; each++)
    {
        files[(*each)[2]] = (*each)[1];
    }

    //
    // In this order: what was found first keeps its place in the text.
    //
    for (auto &[name, kind] : Kinds)
    {
        auto file = files.find(name);
        if (file == files.end())
        {
            continue;
        }
        auto path = folder + L"\\" + std::wstring(file->second.begin(), file->second.end());
        if (auto model = Model::Open(path + L".model", kind))
        {
            m_models.push_back(std::move(model));
        }
    }
}

Reader::~Reader() = default;

std::vector<Found>
Reader::Read(std::wstring const &text,
             SYSTEMTIME const &now) const
{
    auto cut = text.substr(0, LongestText);
    std::vector<bool> taken(cut.size());
    std::vector<Found> all;
    for (auto &model : m_models)
    {
        for (auto &found : Match(*model, cut, now))
        {
            if (!found.length || found.from + found.length > cut.size())
            {
                continue;
            }
            auto from = taken.begin() + found.from;
            auto to = from + found.length;
            if (std::find(from, to, true) == to)
            {
                std::fill(from, to, true);
                all.push_back(std::move(found));
            }
        }
    }
    std::sort(all.begin(), all.end(),
              [](Found const &a, Found const &b) { return a.from < b.from; });
    return all;
}
} // namespace Recognizer
