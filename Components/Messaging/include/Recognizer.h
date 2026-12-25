/*++

Module Name:

    Recognizer.h

Abstract:

    Finds dates, addresses, phone numbers, mail and web addresses in a text with the models of the
    app (the files in the TEE folder).

Environment:

    Any program, plain C++

--*/

#pragma once
#include <memory>
#include <string>
#include <vector>
#include <Windows.h>

namespace Recognizer
{
enum class Kind
{
    Email,
    Url,
    Address,
    Phone,
    Event
};

struct Found
{
    Kind kind;
    size_t from;
    size_t length;
    std::wstring value;

    //
    // Of an event only.
    //
    std::wstring start;
    std::wstring subject;
    std::wstring location;
};

struct Model;

//
// The models of one language. Longer texts are cut like in the original.
//
class Reader
{
  public:
    static constexpr size_t LongestText = 10240;

    //
    // folder ends without a backslash. Without models for the language the general ones are used.
    //
    Reader(std::wstring const &folder,
           std::wstring const &language);
    ~Reader();

    std::vector<Found> Read(std::wstring const &text,
                            SYSTEMTIME const &now) const;

  private:
    std::vector<std::unique_ptr<Model>> m_models;
};
} // namespace Recognizer
