/*++

Module Name:

    MapTests.cpp

Abstract:

    Check decoded header routing and the folder cursor against the 16299
    server tables. No packet, connection or message store is required.

--*/

#include "../MapCatalog.h"

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <iterator>

using namespace BluetoothMap;

namespace
{
unsigned Checks;

void Check(bool result, int line)
{
    if (!result)
    {
        std::fprintf(stderr, "MAP check failed at line %d\n", line);
        std::exit(EXIT_FAILURE);
    }

    ++Checks;
}

#define CHECK(expression) Check((expression), __LINE__)

void CheckFolders()
{
    const wchar_t *const names[] = {L"inbox", L"outbox", L"sent", L"deleted", L"draft"};
    const unsigned ids[] = {0, 1, 2, 4, 3};

    FolderCursor cursor;
    const auto& root = cursor.Current();

    CHECK(!root.Parent);
    CHECK(!*root.Name);
    CHECK(root.Count == 1);
    CHECK(root.Box == Mailbox::None);

    CHECK(cursor.SetPath(3, nullptr) == Response::Success);
    CHECK(&cursor.Current() == &root);

    CHECK(cursor.SetPath(2, L"telecom/msg") == Response::NotFound);
    CHECK(cursor.SetPath(2, L"msg") == Response::NotFound);
    CHECK(cursor.SetPath(2, L"TELECOM") == Response::Success);

    const auto& telecom = cursor.Current();

    CHECK(telecom.Parent == &root);
    CHECK(root.Children[0] == &telecom);
    CHECK(telecom.Box == Mailbox::None);
    CHECK(telecom.Count == 1);

    CHECK(cursor.SetPath(2, L"mSg") == Response::Success);

    const auto& messages = cursor.Current();

    CHECK(messages.Parent == &telecom);
    CHECK(telecom.Children[0] == &messages);
    CHECK(messages.Box == Mailbox::None);
    CHECK(messages.Count == std::size(names));

    for (std::size_t i = 0; i < std::size(names); ++i)
    {
        const auto *folder = messages.Children[i];

        CHECK(folder->Parent == &messages);
        CHECK(std::wcscmp(folder->Name, names[i]) == 0);
        CHECK(static_cast<unsigned>(folder->Box) == ids[i]);
        CHECK(!folder->Count && !folder->Children);

        CHECK(cursor.SetPath(2, names[i]) == Response::Success);
        CHECK(&cursor.Current() == folder);
        CHECK(cursor.SetPath(2, L"inbox") == Response::NotFound);
        CHECK(&cursor.Current() == folder);

        //
        // A failed search after a move up leaves the parent selected.
        //
        CHECK(cursor.SetPath(3, L"unknown") == Response::NotFound);
        CHECK(&cursor.Current() == &messages);
    }

    CHECK(cursor.SetPath(0, L"inbox") == Response::Success);
    CHECK(cursor.SetPath(3, L"DRAFT") == Response::Success);
    CHECK(cursor.Current().Box == Mailbox::Draft);
    CHECK(cursor.SetPath(1, L"") == Response::Success);
    CHECK(&cursor.Current() == &messages);

    FolderCursor other;

    CHECK(&other.Current() == &root);
    CHECK(cursor.SetPath(2, L"") == Response::Success);
    CHECK(&cursor.Current() == &root);
    CHECK(cursor.SetPath(3, L"telecom") == Response::Success);
    CHECK(cursor.SetPath(2, nullptr) == Response::Success);
    CHECK(&cursor.Current() == &root);

    CHECK(static_cast<unsigned>(Response::Success) == 0x20);
    CHECK(static_cast<unsigned>(Response::NotFound) == 0x44);
}

void CheckListings()
{
    const std::string start = "<?xml version=\"1.0\"?>\r\n"
                              "<!DOCTYPE folder-listing SYSTEM \"obex-folder-listing.dtd\">\r\n"
                              "<folder-listing version=\"1.0\">\r\n";
    const std::string parent = start + "<parent-folder />\r\n";
    const std::string end = "</folder-listing>\r\n";
    const std::string last = "<folder name=\"deleted\" />\r\n<folder name=\"draft\" />\r\n";

    FolderCursor cursor;
    auto listing = cursor.List();

    CHECK(!listing.SizeOnly);
    CHECK(listing.Body == start + "<folder name=\"telecom\" />\r\n" + end);
    CHECK(cursor.List(1, 1).Body == start + end);
    CHECK(cursor.List(0).FolderCount == 1);

    CHECK(cursor.SetPath(2, L"telecom") == Response::Success);
    CHECK(cursor.List().Body == parent + "<folder name=\"msg\" />\r\n" + end);
    CHECK(cursor.SetPath(2, L"msg") == Response::Success);

    listing = cursor.List(0, 0xffff);
    CHECK(listing.SizeOnly);
    CHECK(listing.FolderCount == 5);
    CHECK(listing.Body.empty());

    CHECK(cursor.List().Body == parent +
          "<folder name=\"inbox\" />\r\n"
          "<folder name=\"outbox\" />\r\n"
          "<folder name=\"sent\" />\r\n" + last + end);
    CHECK(cursor.List(2, 3).Body == parent + last + end);
    CHECK(cursor.List(0xffff, 3).Body == parent + last + end);
    CHECK(cursor.List(1, 4).Body == parent + "<folder name=\"draft\" />\r\n" + end);
    CHECK(cursor.List(3, 5).Body == parent + end);
    CHECK(cursor.List(0xffff, 0xffff).Body == parent + end);

    CHECK(cursor.SetPath(2, L"deleted") == Response::Success);
    CHECK(cursor.List().Body == parent + end);
    CHECK(cursor.List(0).SizeOnly);
    CHECK(cursor.List(0).FolderCount == 0);
    CHECK(cursor.Current().Box == Mailbox::Deleted);
}

void CheckObjects()
{
    struct Expected
    {
        const char *Type;
        Object Put;
        Object Get;
    };

    const Expected cases[] =
    {
        {"x-bt/MAP-NotificationRegistration", Object::NotificationRegistration, Object::Rejected},
        {"x-bt/messageStatus",                Object::MessageStatus,            Object::Rejected},
        {"x-bt/message",                      Object::Message,                  Object::Message},
        {"x-bt/MAP-messageUpdate",            Object::UpdateInbox,              Object::Rejected},
        {"x-obex/folder-listing",             Object::Rejected,                 Object::FolderListing},
        {"x-bt/MAP-msg-listing",              Object::Rejected,                 Object::MessagesListing},
        {"X-BT/MESSAGE",                      Object::Message,                  Object::Message},
        {"x-bt/map-msg-listing",              Object::Rejected,                 Object::MessagesListing},
        {"x-bt/MAP-event-report",             Object::Rejected,                 Object::Rejected},
        {"x-bt/message ",                     Object::Rejected,                 Object::Rejected},
        {"x-bt/messageStatusExtra",           Object::Rejected,                 Object::Rejected},
        {"",                                  Object::Rejected,                 Object::Rejected},
        {nullptr,                             Object::Rejected,                 Object::Rejected}
    };

    for (const auto& entry : cases)
    {
        CHECK(SelectObject(Operation::Put, entry.Type) == entry.Put);
        CHECK(SelectObject(Operation::Get, entry.Type) == entry.Get);
    }

    CHECK(static_cast<unsigned>(Operation::Put) == 2);
    CHECK(static_cast<unsigned>(Operation::Get) == 3);
}
}

int main()
{
    CheckFolders();
    CheckListings();
    CheckObjects();

    std::printf("MAP folders and object selection passed %u checks\n", Checks);
    return EXIT_SUCCESS;
}
