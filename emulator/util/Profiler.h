/* This file is part of UKNCBTL, distributed under the GNU LGPL v3 or later. */
#ifndef UKNCBTL_EMULATOR_UTIL_PROFILER_H_INCLUDED
#define UKNCBTL_EMULATOR_UTIL_PROFILER_H_INCLUDED

// No Tracy headers, client, or argument evaluation in ordinary builds.
#ifdef UKNCBTL_ENABLE_TRACY
#include <tracy/Tracy.hpp>
#define UKNC_PROFILE_SCOPE(name) ZoneScopedN(name)
#define UKNC_PROFILE_VALUE(value) ZoneValue(value)
#define UKNC_PROFILE_MESSAGE(message) TracyMessageL(message)
#define UKNC_PROFILE_FRAME() FrameMark
#define UKNC_PROFILE_THREAD(name) tracy::SetThreadName(name)
#else
#define UKNC_PROFILE_SCOPE(name) ((void)0)
#define UKNC_PROFILE_VALUE(value) ((void)0)
#define UKNC_PROFILE_MESSAGE(message) ((void)0)
#define UKNC_PROFILE_FRAME() ((void)0)
#define UKNC_PROFILE_THREAD(name) ((void)0)
#endif

#endif // UKNCBTL_EMULATOR_UTIL_PROFILER_H_INCLUDED
