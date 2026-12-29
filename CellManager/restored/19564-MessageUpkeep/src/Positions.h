/*++

Module Name:

    Positions.h

Abstract:

    Fills the places of functions that are not used here, in interfaces known only by position.

--*/

#pragma once
#include <windows.h>
#include <unknwn.h>

template <class Base, int Count>
struct Skip : Skip<Base, Count - 1>
{
    //
    // The parameter is a different one each time. The same would replace the function before it, and
    // not take a place of its own.
    //
    virtual void Unused(Skip<Base, Count - 1> *) = 0;
};

template <class Base>
struct Skip<Base, 0> : Base
{
};
