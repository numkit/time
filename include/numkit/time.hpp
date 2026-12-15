/// @file time.hpp
/// @defgroup group_time Date, Calendar, and Duration APIs
/// @brief Clock queries, legacy serial dates, calendar utilities, and `datetime` / `duration` / `calendarDuration` classes.
#pragma once

#include <keel/core.h>
#include <keel/memory.h>
#include <keel/ref.h>

#include <numkit/value/value.hpp>
#include <numkit/value/value_out.hpp>

#ifndef NUMKIT_TIME_API
#  if defined(_WIN32) || defined(__CYGWIN__)
#    if defined(NUMKIT_TIME_EXPORTS)
#      define NUMKIT_TIME_API __declspec(dllexport)
#    elif defined(NUMKIT_TIME_STATIC)
#      define NUMKIT_TIME_API
#    else
#      define NUMKIT_TIME_API __declspec(dllimport)
#    endif
#  else
#    if defined(__GNUC__) && __GNUC__ >= 4
#      define NUMKIT_TIME_API __attribute__((visibility("default")))
#    else
#      define NUMKIT_TIME_API
#    endif
#  endif
#endif

namespace numkit {
class PluginContext;
} // namespace numkit

namespace numkit::time {

/// @addtogroup group_time
/// @{

/// @brief Register all date, time, duration, and datetime builtins and classes into \p ctx.
/// @param ctx  Target plugin context receiving the time entries and classes.
NUMKIT_TIME_API void install(PluginContext &ctx);

// ── Clock & System Timers ─────────────────────────────────────────────────────

/// @brief Return current local date and time as a 6-element vector (`clock()`).
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `1 x 6` `DOUBLE` vector `[year, month, day, hour, minute, second]`.
[[nodiscard]] NUMKIT_TIME_API Value clock(keel::Allocator *mr = nullptr);

/// @brief Return current local date formatted as `'dd-mmm-yyyy'` (`date()`).
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `CHAR` row vector containing the formatted local date.
[[nodiscard]] NUMKIT_TIME_API Value date(keel::Allocator *mr = nullptr);

/// @brief Return cumulative process CPU time in seconds (`cputime()`).
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `DOUBLE` scalar CPU seconds.
[[nodiscard]] NUMKIT_TIME_API Value cputime(keel::Allocator *mr = nullptr);

/// @brief Return current local wall-clock time as a serial date number (`now()`).
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `DOUBLE` scalar serial day number.
[[nodiscard]] NUMKIT_TIME_API Value now(keel::Allocator *mr = nullptr);

/// @brief Compute elapsed seconds between two 6-column date vectors (`etime(t2, t1)`).
/// @param t2  End date vector matrix (`N x 6` or `1 x 6`).
/// @param t1  Start date vector matrix (`N x 6` or `1 x 6`).
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    Column vector of elapsed seconds (`t2 - t1`).
[[nodiscard]] NUMKIT_TIME_API Value etime(const Value &t2, const Value &t1, keel::Allocator *mr = nullptr);

// ── Calendar & Date Conversions ───────────────────────────────────────────────

/// @brief Compute week number of the year for serial date numbers (`weeknum(d[, weekStart[, european]])`).
/// @param d          Serial date number array.
/// @param weekStart  Optional 1-based start of week (`1` = Sunday .. `7` = Saturday; unset defaults to `1`).
/// @param european   Optional nonzero flag enabling the ISO 4-day first-week rule.
/// @param mr         Memory resource for output allocation (`nullptr` for process default).
/// @return           Same-shape `DOUBLE` array of 1-based week numbers.
[[nodiscard]] NUMKIT_TIME_API Value weeknum(
    const Value &d,
    const Value &weekStart = Value(),
    const Value &european = Value(),
    keel::Allocator *mr = nullptr);

/// @brief Add a quantity of calendar or clock units to a scalar serial date (`addtodate(d, quantity, unit)`).
/// @param d         Scalar serial date number.
/// @param quantity  Scalar numeric offset.
/// @param unit      Unit name (`'year'`, `'month'`, `'day'`, `'hour'`, `'minute'`, `'second'`, `'millisecond'`).
/// @param mr        Memory resource for output allocation (`nullptr` for process default).
/// @return          `DOUBLE` scalar shifted serial date number.
[[nodiscard]] NUMKIT_TIME_API Value addtodate(
    const Value &d,
    const Value &quantity,
    const Value &unit,
    keel::Allocator *mr = nullptr);

/// @brief Convert date strings, date vectors, or component arrays to serial date numbers (`datenum(x, ...)`).
/// @param x     Date text, cell/string array, `N x 3`/`N x 6` date vector matrix, or year array.
/// @param opts  Optional format string or remaining `(M, D[, H, MI, S])` components.
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
/// @return      `DOUBLE` scalar or array of serial date numbers.
[[nodiscard]] NUMKIT_TIME_API Value datenum(
    const Value &x,
    keel::ArrayRef<Value> opts = {},
    keel::Allocator *mr = nullptr);

/// @brief Compute day-of-week numbers and optional names (`[day, name] = weekday(d[, form[, locale]])`).
/// @param d       Serial date number array or date text.
/// @param form    Optional name format (`'short'` default or `'long'`).
/// @param locale  Optional locale selector (`'local'` or `'en_US'`).
/// @param outs    Output slice receiving `[day]` or `[day, name]`.
/// @param mr      Memory resource for output allocation (`nullptr` for process default).
NUMKIT_TIME_API void weekday(
    const Value &d,
    const Value &form,
    const Value &locale,
    keel::MutArrayRef<Value> outs,
    keel::Allocator *mr = nullptr);

/// @overload
/// @param d       Serial date number array or date text.
/// @param form    Optional name format (`'short'` default or `'long'`).
/// @param locale  Optional locale selector (`'local'` or `'en_US'`).
/// @param mr      Memory resource for output allocation (`nullptr` for process default).
/// @return        `DOUBLE` array of 1-based day-of-week indices (`1` = Sunday .. `7` = Saturday).
[[nodiscard]] inline Value weekday(
    const Value &d,
    const Value &form = Value(),
    const Value &locale = Value(),
    keel::Allocator *mr = nullptr)
{
    Value out;
    weekday(d, form, locale, keel::MutArrayRef<Value>(&out, 1u), mr);
    return out;
}

/// @brief Typed multi-output @ref weekday returning `[day]` or `[day, name]`.
/// @tparam N      Output arity in `[1, 2]`.
/// @param d       Serial date number array or date text.
/// @param form    Optional name format (`'short'` default or `'long'`).
/// @param locale  Optional locale selector (`'local'` or `'en_US'`).
/// @param mr      Memory resource for output allocation (`nullptr` for process default).
/// @return        Structured tuple `{day[, name]}`.
template <keel::usize N> requires (N >= 1u && N <= 2u)
[[nodiscard]] inline ValueOut<N> weekday(
    const Value &d,
    const Value &form = Value(),
    const Value &locale = Value(),
    keel::Allocator *mr = nullptr)
{
    Value buf[N];
    weekday(d, form, locale, keel::MutArrayRef<Value>(buf, N), mr);
    return moveValueOut<N>(buf);
}

/// @brief Convert dates to astronomical Julian date numbers (`juliandate(x, ...)`).
/// @param x     Serial date array, `N x 3`/`N x 6` date matrix, date text, or year array.
/// @param opts  Optional format string or remaining `(M, D[, H, MI, S])` components.
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
/// @return      `DOUBLE` Julian date numbers.
[[nodiscard]] NUMKIT_TIME_API Value juliandate(
    const Value &x,
    keel::ArrayRef<Value> opts = {},
    keel::Allocator *mr = nullptr);

/// @brief Convert dates to Modified Julian Date (MJD) numbers (`mjuliandate(x, ...)`).
/// @param x     Serial date array, `N x 3`/`N x 6` date matrix, date text, or year array.
/// @param opts  Optional format string or remaining `(M, D[, H, MI, S])` components.
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
/// @return      `DOUBLE` Modified Julian Date numbers.
[[nodiscard]] NUMKIT_TIME_API Value mjuliandate(
    const Value &x,
    keel::ArrayRef<Value> opts = {},
    keel::Allocator *mr = nullptr);

/// @brief Return last day of the month for given years and months (`eomday(y, m)`).
/// @param y   Year scalar or array.
/// @param m   Month scalar or array (`1..12`).
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `DOUBLE` scalar or array of month lengths (`28..31`).
[[nodiscard]] NUMKIT_TIME_API Value eomday(const Value &y, const Value &m, keel::Allocator *mr = nullptr);

/// @brief Return a `6 x 7` calendar matrix for a month (`calendar([dOrYear[, month]])`).
/// @param dOrYear  Optional serial date number (1-arg) or year (2-arg); unset uses current month.
/// @param month    Optional 1-based month (`1..12`) when \p dOrYear specifies a year.
/// @param mr       Memory resource for output allocation (`nullptr` for process default).
/// @return         `6 x 7` `DOUBLE` calendar grid (`0` for padding cells).
[[nodiscard]] NUMKIT_TIME_API Value calendar(
    const Value &dOrYear = Value(),
    const Value &month = Value(),
    keel::Allocator *mr = nullptr);

/// @brief Format serial date numbers or date vectors as text (`datestr(d[, dateform[, pivotyear]])`).
/// @param d          Serial date array, `N x 6` date vector matrix, or date text (unset uses `now`).
/// @param dateform   Optional format token string or legacy format code (`0..31`).
/// @param pivotyear  Optional pivot year for two-digit year parsing.
/// @param mr         Memory resource for output allocation (`nullptr` for process default).
/// @return           `CHAR` row vector (single date) or `N x W` `CHAR` matrix (multiple dates).
[[nodiscard]] NUMKIT_TIME_API Value datestr(
    const Value &d = Value(),
    const Value &dateform = Value(),
    const Value &pivotyear = Value(),
    keel::Allocator *mr = nullptr);

/// @brief Split serial dates or date strings into date components (`[Y, M, D, H, MI, S] = datevec(d[, fmt[, pivotyear]])`).
/// @param d          Serial date array or date text.
/// @param fmt        Optional explicit legacy format pattern when \p d is text.
/// @param pivotyear  Optional pivot year for two-digit year parsing.
/// @param outs       Output slice receiving `N x 6` matrix (1 output) or up to 6 component arrays `[Y, M, D, H, MI, S]`.
/// @param mr         Memory resource for output allocation (`nullptr` for process default).
NUMKIT_TIME_API void datevec(
    const Value &d,
    const Value &fmt,
    const Value &pivotyear,
    keel::MutArrayRef<Value> outs,
    keel::Allocator *mr = nullptr);

/// @overload
/// @param d          Serial date array or date text.
/// @param fmt        Optional explicit legacy format pattern when \p d is text.
/// @param pivotyear  Optional pivot year for two-digit year parsing.
/// @param mr         Memory resource for output allocation (`nullptr` for process default).
/// @return           `N x 6` `DOUBLE` matrix `[Y, M, D, H, MI, S]`.
[[nodiscard]] inline Value datevec(
    const Value &d,
    const Value &fmt = Value(),
    const Value &pivotyear = Value(),
    keel::Allocator *mr = nullptr)
{
    Value out;
    datevec(d, fmt, pivotyear, keel::MutArrayRef<Value>(&out, 1u), mr);
    return out;
}

/// @brief Typed multi-output @ref datevec returning `[Y]` through `[Y, M, D, H, MI, S]`.
/// @tparam N         Output arity in `[1, 6]`.
/// @param d          Serial date array or date text.
/// @param fmt        Optional explicit legacy format pattern when \p d is text.
/// @param pivotyear  Optional pivot year for two-digit year parsing.
/// @param mr         Memory resource for output allocation (`nullptr` for process default).
/// @return           Structured tuple of `N` date component arrays.
template <keel::usize N> requires (N >= 1u && N <= 6u)
[[nodiscard]] inline ValueOut<N> datevec(
    const Value &d,
    const Value &fmt = Value(),
    const Value &pivotyear = Value(),
    keel::Allocator *mr = nullptr)
{
    Value buf[N];
    datevec(d, fmt, pivotyear, keel::MutArrayRef<Value>(buf, N), mr);
    return moveValueOut<N>(buf);
}

/// @brief Convert serial date numbers to `YYYYMMDD` integers (`yyyymmdd(d)`).
/// @param d   Serial date number array.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    Same-shape `DOUBLE` array of `YYYYMMDD` integers.
[[nodiscard]] NUMKIT_TIME_API Value yyyymmdd(const Value &d, keel::Allocator *mr = nullptr);

// ── Duration & CalendarDuration ───────────────────────────────────────────────

/// @brief Construct a `duration` object or array (`duration([H, MI, S[, MS]][, 'Format', fmt])`).
/// @param args  Constructor positional components and optional `'Format'` Name-Value pair.
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
/// @return      `duration` object Value.
[[nodiscard]] NUMKIT_TIME_API Value duration(keel::ArrayRef<Value> args = {}, keel::Allocator *mr = nullptr);

/// @brief Construct a `calendarDuration` object or array (`calendarDuration(Y, M, D[, H, MI, S])`).
/// @param args  Constructor positional calendar components.
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
/// @return      `calendarDuration` object Value.
[[nodiscard]] NUMKIT_TIME_API Value calendarDuration(keel::ArrayRef<Value> args = {}, keel::Allocator *mr = nullptr);

/// @brief Construct a `duration` from seconds or extract seconds from a `duration` (`seconds(x)`).
/// @param x   Numeric array or `duration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `duration` array or `DOUBLE` array of seconds.
[[nodiscard]] NUMKIT_TIME_API Value seconds(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `duration` from milliseconds or extract milliseconds from a `duration` (`milliseconds(x)`).
/// @param x   Numeric array or `duration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `duration` array or `DOUBLE` array of milliseconds.
[[nodiscard]] NUMKIT_TIME_API Value milliseconds(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `duration` from minutes or extract minutes from a `duration` (`minutes(x)`).
/// @param x   Numeric array or `duration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `duration` array or `DOUBLE` array of minutes.
[[nodiscard]] NUMKIT_TIME_API Value minutes(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `duration` from hours or extract hours from a `duration` (`hours(x)`).
/// @param x   Numeric array or `duration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `duration` array or `DOUBLE` array of hours.
[[nodiscard]] NUMKIT_TIME_API Value hours(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `duration` from fixed 24-hour days or extract days from a `duration` (`days(x)`).
/// @param x   Numeric array or `duration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `duration` array or `DOUBLE` array of days.
[[nodiscard]] NUMKIT_TIME_API Value days(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `duration` from mean Gregorian years or extract years from a `duration` (`years(x)`).
/// @param x   Numeric array or `duration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `duration` array or `DOUBLE` array of years.
[[nodiscard]] NUMKIT_TIME_API Value years(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `calendarDuration` from calendar days or extract days (`caldays(x)`).
/// @param x   Finite integer array or `calendarDuration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `calendarDuration` array or `DOUBLE` array of calendar days.
[[nodiscard]] NUMKIT_TIME_API Value caldays(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `calendarDuration` from calendar weeks or extract weeks (`calweeks(x)`).
/// @param x   Finite integer array or `calendarDuration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `calendarDuration` array or `DOUBLE` array of calendar weeks.
[[nodiscard]] NUMKIT_TIME_API Value calweeks(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `calendarDuration` from calendar months or extract months (`calmonths(x)`).
/// @param x   Finite integer array or `calendarDuration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `calendarDuration` array or `DOUBLE` array of calendar months.
[[nodiscard]] NUMKIT_TIME_API Value calmonths(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `calendarDuration` from calendar quarters or extract quarters (`calquarters(x)`).
/// @param x   Finite integer array or `calendarDuration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `calendarDuration` array or `DOUBLE` array of calendar quarters.
[[nodiscard]] NUMKIT_TIME_API Value calquarters(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Construct a `calendarDuration` from calendar years or extract years (`calyears(x)`).
/// @param x   Finite integer array or `calendarDuration` object.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `calendarDuration` array or `DOUBLE` array of calendar years.
[[nodiscard]] NUMKIT_TIME_API Value calyears(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Test whether \p x is a `duration` array (`isduration(x)`).
/// @param x   Input Value.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `LOGICAL` scalar `true` when \p x has class `'duration'`.
[[nodiscard]] NUMKIT_TIME_API Value isduration(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Test whether \p x is a `calendarDuration` array (`iscalendarduration(x)`).
/// @param x   Input Value.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `LOGICAL` scalar `true` when \p x has class `'calendarDuration'`.
[[nodiscard]] NUMKIT_TIME_API Value iscalendarduration(const Value &x, keel::Allocator *mr = nullptr);

// ── Datetime & NaT ────────────────────────────────────────────────────────────

/// @brief Construct a `datetime` object or array (`datetime(...)`).
/// @param args  Constructor inputs (text, datevec, Y/M/D[/H/MI/S[/MS]], or `'ConvertFrom'`/`'Format'`/`'TimeZone'`/`'InputFormat'` pairs).
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
/// @return      `datetime` object Value.
[[nodiscard]] NUMKIT_TIME_API Value datetime(keel::ArrayRef<Value> args = {}, keel::Allocator *mr = nullptr);

/// @brief Create a Not-a-Time (`NaT`) `datetime` array (`NaT([sz])`).
/// @param args  Optional scalar size, 2-element size vector, or `(r, c)` extents.
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
/// @return      `datetime` array populated with `NaT` values.
[[nodiscard]] NUMKIT_TIME_API Value NaT(keel::ArrayRef<Value> args = {}, keel::Allocator *mr = nullptr);

/// @brief Test whether \p x is a `datetime` array (`isdatetime(x)`).
/// @param x   Input Value.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    `LOGICAL` scalar `true` when \p x has class `'datetime'`.
[[nodiscard]] NUMKIT_TIME_API Value isdatetime(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Identify `NaT` elements in a `datetime` array (`isnat(x)`).
/// @param x   Input Value.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    Same-shape `LOGICAL` array (`false` scalar for non-`datetime` inputs).
[[nodiscard]] NUMKIT_TIME_API Value isnat(const Value &x, keel::Allocator *mr = nullptr);

/// @brief Create an empty `datetime` array with at least one zero-length dimension (`datetime.empty(...)`).
/// @param args  Zero-length dimension specifiers (default `0 x 0`).
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
/// @return      Empty `datetime` array.
[[nodiscard]] NUMKIT_TIME_API Value datetimeEmpty(keel::ArrayRef<Value> args = {}, keel::Allocator *mr = nullptr);

/// @brief Extract calendar or ISO year numbers from a date/datetime input (`year(t[, kind])`).
/// @param t    Input `datetime`, serial date number, or text date.
/// @param opt  Optional kind (`'iso'` / `'gregorian'`) or explicit parse format for text.
/// @param mr   Memory resource for output allocation (`nullptr` for process default).
/// @return     `DOUBLE` array of year numbers.
[[nodiscard]] NUMKIT_TIME_API Value year(const Value &t, const Value &opt = Value(), keel::Allocator *mr = nullptr);

/// @brief Extract month numbers or names from a date/datetime input (`month(t[, kind])`).
/// @param t    Input `datetime`, serial date number, or text date.
/// @param opt  Optional kind (`'monthofyear'` / `'name'` / `'shortname'`) or explicit parse format.
/// @param mr   Memory resource for output allocation (`nullptr` for process default).
/// @return     `DOUBLE` array or `CELL` array of month names.
[[nodiscard]] NUMKIT_TIME_API Value month(const Value &t, const Value &opt = Value(), keel::Allocator *mr = nullptr);

/// @brief Extract day-of-month, day-of-year, or day-of-week from a date/datetime input (`day(t[, kind])`).
/// @param t    Input `datetime`, serial date number, or text date.
/// @param opt  Optional kind (`'dayofmonth'`, `'dayofyear'`, `'dayofweek'`, `'iso-dayofweek'`, `'name'`, `'shortname'`) or format.
/// @param mr   Memory resource for output allocation (`nullptr` for process default).
/// @return     `DOUBLE` array or `CELL` array of weekday names.
[[nodiscard]] NUMKIT_TIME_API Value day(const Value &t, const Value &opt = Value(), keel::Allocator *mr = nullptr);

/// @brief Extract hour component from a date/datetime input (`hour(t[, fmt])`).
/// @param t    Input `datetime`, serial date number, or text date.
/// @param opt  Optional explicit parse format for text inputs.
/// @param mr   Memory resource for output allocation (`nullptr` for process default).
/// @return     `DOUBLE` array of hour numbers (`0..23`).
[[nodiscard]] NUMKIT_TIME_API Value hour(const Value &t, const Value &opt = Value(), keel::Allocator *mr = nullptr);

/// @brief Extract minute component from a date/datetime input (`minute(t[, fmt])`).
/// @param t    Input `datetime`, serial date number, or text date.
/// @param opt  Optional explicit parse format for text inputs.
/// @param mr   Memory resource for output allocation (`nullptr` for process default).
/// @return     `DOUBLE` array of minute numbers (`0..59`).
[[nodiscard]] NUMKIT_TIME_API Value minute(const Value &t, const Value &opt = Value(), keel::Allocator *mr = nullptr);

/// @brief Extract second-of-minute or second-of-day from a date/datetime input (`second(t[, kind])`).
/// @param t    Input `datetime`, serial date number, or text date.
/// @param opt  Optional kind (`'secondofminute'` / `'secondofday'`) or explicit parse format.
/// @param mr   Memory resource for output allocation (`nullptr` for process default).
/// @return     `DOUBLE` array of seconds.
[[nodiscard]] NUMKIT_TIME_API Value second(const Value &t, const Value &opt = Value(), keel::Allocator *mr = nullptr);

/// @brief Extract year, month, and day components from a `datetime` array (`[y, m, d] = ymd(t)`).
/// @param t     Input `datetime` array.
/// @param outs  Output slice receiving up to 3 `DOUBLE` component arrays.
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
NUMKIT_TIME_API void ymd(const Value &t, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);

/// @overload
/// @param t   Input `datetime` array.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    Year `DOUBLE` array.
[[nodiscard]] inline Value ymd(const Value &t, keel::Allocator *mr = nullptr)
{ Value out; ymd(t, keel::MutArrayRef<Value>(&out, 1u), mr); return out; }

/// @brief Typed multi-output @ref ymd returning `[y]` through `[y, m, d]`.
/// @tparam N  Output arity in `[1, 3]`.
/// @param t   Input `datetime` array.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    Structured tuple of `N` `DOUBLE` arrays.
template <keel::usize N> requires (N >= 1u && N <= 3u)
[[nodiscard]] inline ValueOut<N> ymd(const Value &t, keel::Allocator *mr = nullptr)
{ Value buf[N]; ymd(t, keel::MutArrayRef<Value>(buf, N), mr); return moveValueOut<N>(buf); }

/// @brief Extract hour, minute, and second components from a `datetime` or `duration` array (`[h, m, s] = hms(t)`).
/// @param t     Input `datetime` or `duration` array.
/// @param outs  Output slice receiving up to 3 `DOUBLE` component arrays.
/// @param mr    Memory resource for output allocation (`nullptr` for process default).
NUMKIT_TIME_API void hms(const Value &t, keel::MutArrayRef<Value> outs, keel::Allocator *mr = nullptr);

/// @overload
/// @param t   Input `datetime` or `duration` array.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    Hour `DOUBLE` array.
[[nodiscard]] inline Value hms(const Value &t, keel::Allocator *mr = nullptr)
{ Value out; hms(t, keel::MutArrayRef<Value>(&out, 1u), mr); return out; }

/// @brief Typed multi-output @ref hms returning `[h]` through `[h, m, s]`.
/// @tparam N  Output arity in `[1, 3]`.
/// @param t   Input `datetime` or `duration` array.
/// @param mr  Memory resource for output allocation (`nullptr` for process default).
/// @return    Structured tuple of `N` `DOUBLE` arrays.
template <keel::usize N> requires (N >= 1u && N <= 3u)
[[nodiscard]] inline ValueOut<N> hms(const Value &t, keel::Allocator *mr = nullptr)
{ Value buf[N]; hms(t, keel::MutArrayRef<Value>(buf, N), mr); return moveValueOut<N>(buf); }

/// @}

} // namespace numkit::time
