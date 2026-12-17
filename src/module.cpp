// src/module.cpp
// Registration table and plugin entry point for numkit_time.

#include <keel/ref.h>

#include <numkit/sys/bind.hpp>
#include <numkit/sys/plugin.hpp>
#include <numkit/time.hpp>

#include "time_internal.hpp"

namespace numkit::time {

namespace {

using sys::entry;
using sys::entryMulti;
using sys::entryOpts;

constexpr BuiltinEntry kTimeBuiltins[] = {
    entry<"clock",              &clock>(),
    entry<"date",               &date>(),
    entry<"cputime",            &cputime>(),
    entry<"now",                &now>(),
    entry<"etime",              &etime>(),
    entry<"weeknum",            &weeknum, 1u>(),
    entry<"addtodate",          &addtodate>(),
    entryOpts<"datenum",        1u, 1u, &datenum>(),
    entryMulti<"weekday",       1u, 3u, 2u, &weekday>(),
    entryOpts<"juliandate",     1u, 1u, &juliandate>(),
    entryOpts<"mjuliandate",    1u, 1u, &mjuliandate>(),
    entry<"eomday",             &eomday>(),
    entry<"calendar",           &calendar, 0u>(),
    entry<"datestr",            &datestr, 1u>(),
    entryMulti<"datevec",       1u, 3u, 6u, &datevec>(),
    entry<"yyyymmdd",           &yyyymmdd>(),

    entry<"seconds",            &seconds>(),
    entry<"milliseconds",       &milliseconds>(),
    entry<"minutes",            &minutes>(),
    entry<"hours",              &hours>(),
    entry<"days",               &days>(),
    entry<"years",              &years>(),

    entry<"caldays",            &caldays>(),
    entry<"calweeks",           &calweeks>(),
    entry<"calmonths",          &calmonths>(),
    entry<"calquarters",        &calquarters>(),
    entry<"calyears",           &calyears>(),

    entry<"isdatetime",         &isdatetime>(),
    entry<"isduration",         &isduration>(),
    entry<"iscalendarduration", &iscalendarduration>(),
    entry<"isnat",              &isnat>(),

    entryOpts<"duration",         0u, 0u, &duration>(),
    entryOpts<"calendarDuration", 0u, 0u, &calendarDuration>(),
    entryOpts<"datetime",         0u, 0u, &datetime>(),
    entryOpts<"NaT",              0u, 0u, &NaT>(),

    entry<"year",               &year, 1u>(),
    entry<"month",              &month, 1u>(),
    entry<"day",                &day, 1u>(),
    entry<"hour",               &hour, 1u>(),
    entry<"minute",             &minute, 1u>(),
    entry<"second",             &second, 1u>(),
    entryMulti<"ymd",           1u, 1u, 3u, &ymd>(),
    entryMulti<"hms",           1u, 1u, 3u, &hms>(),
};

constexpr BuiltinEntry kDatetimeNsBuiltins[] = {
    entryOpts<"empty",          0u, 0u, &datetimeEmpty>(),
};

constexpr HelpItem kTimeHelp[] = {
    {"clock", "clock()", "Current local date and time vector"},
    {"date", "date()", "Current date char vector"},
    {"now", "now()", "Current serial date number"},
    {"cputime", "cputime()", "Elapsed CPU seconds"},
    {"etime", "etime(T2, T1)", "Elapsed time between date vectors"},
    {"datestr", "datestr(D, [FORMAT])", "Format serial date or datetime as text"},
    {"datenum", "datenum(S)", "Convert date text/vector to serial date number"},
    {"datevec", "datevec(D)", "Convert date to [Y M D H MI S] components"},
    {"datetime", "datetime(...)", "Construct datetime array"},
    {"duration", "duration(...)", "Construct fixed-length duration"},
    {"calendarDuration", "calendarDuration(...)", "Construct calendar duration"},
};

} // namespace

void install(PluginContext &ctx)
{
    ctx.registerFunctions("time", keel::ArrayRef<BuiltinEntry>(kTimeBuiltins));
    ctx.registerFunctions("", keel::ArrayRef<BuiltinEntry>(kTimeBuiltins));
    detail::registerDurationClass(ctx);
    detail::registerCalDurClass(ctx);
    detail::registerDatetimeClass(ctx);
    ctx.registerFunctions("datetime", keel::ArrayRef<BuiltinEntry>(kDatetimeNsBuiltins));
    ctx.registerHelpTopic("timefun", "Time, dates and calendars.",
                          false, keel::ArrayRef<HelpItem>(kTimeHelp));
}

} // namespace numkit::time

#if !defined(NUMKIT_TIME_STATIC)
extern "C" NUMKIT_PLUGIN_EXPORT keel::u32 numkit_plugin_abi_version() noexcept
{
    return NUMKIT_PLUGIN_ABI_VERSION;
}

extern "C" NUMKIT_PLUGIN_EXPORT bool numkit_plugin_init(numkit::PluginContext &ctx)
{
    if (ctx.abiVersion() != NUMKIT_PLUGIN_ABI_VERSION)
        return false;
    numkit::time::install(ctx);
    return true;
}
#endif
