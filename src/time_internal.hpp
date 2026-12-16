// src/time_internal.hpp
// Shared calendar helpers, object payloads, and class registration declarations for numkit_time.
#pragma once

#include <keel/algo.h>
#include <keel/arena.h>
#include <keel/array.h>
#include <keel/calendar.h>
#include <keel/core.h>
#include <keel/format.h>
#include <keel/math.h>
#include <keel/memory.h>
#include <keel/number.h>
#include <keel/ref.h>
#include <keel/smart_ptr.h>
#include <keel/string.h>
#include <keel/time.h>
#include <keel/utf8.h>

#include <numkit/sys/plugin.hpp>
#include <numkit/time.hpp>
#include <numkit/value/argcheck.hpp>
#include <numkit/value/error.hpp>
#include <numkit/value/object.hpp>
#include <numkit/value/value.hpp>

namespace numkit::time::detail {

inline keel::Allocator *allocOf(CallContext &ctx, keel::Allocator *mr = nullptr) noexcept
{
    if (mr)
        return mr;
    return (ctx.engine && ctx.engine->allocator()) ? ctx.engine->allocator() : keel::default_allocator();
}

inline keel::f64 nowSerialDay() noexcept
{
    return keel::kSerialDayUnixEpoch + keel::as<keel::f64>(keel::wall_clock_us()) / 86400000000.0;
}

inline keel::i32 currentCentury() noexcept
{
    return keel::as<keel::i32>((keel::local_time().year / 100) * 100);
}

inline keel::f64 addCalendarMonths(keel::f64 serialDay, keel::i64 deltaMonths,
                                   keel::i64 deltaDays, keel::f64 deltaSeconds) noexcept
{
    if (!keel::is_finite(serialDay))
        return keel::kNaN;
    const keel::CivilDateTime c = keel::decompose_serial_day(serialDay);
    keel::i64 yNew = 0;
    keel::i32 mNew = 1;
    keel::i32 dNew = 1;
    keel::calendar_add_months(c.year, c.month, c.day, deltaMonths, yNew, mNew, dNew);
    return keel::compose_serial_day(
        keel::as<keel::f64>(yNew),
        keel::as<keel::f64>(mNew),
        keel::as<keel::f64>(dNew) + keel::as<keel::f64>(deltaDays),
        keel::as<keel::f64>(c.hour),
        keel::as<keel::f64>(c.minute),
        c.second + deltaSeconds);
}

inline keel::String formatDateTimeElem(keel::f64 serialDay, keel::StringRef fmt,
                                       bool anyTimeInArray, keel::Allocator *alloc = nullptr)
{
    const keel::CivilDateTime c = keel::decompose_serial_day(serialDay);
    if (c.is_nat)
        return keel::String::from("NaT", alloc ? alloc : keel::default_allocator());
    const keel::StringRef effFmt = !fmt.empty()
        ? fmt
        : (anyTimeInArray ? keel::StringRef("dd-MMM-uuuu HH:mm:ss") : keel::StringRef("dd-MMM-uuuu"));
    return keel::format_iso_datetime(c, effFmt, alloc ? alloc : keel::default_allocator());
}

// ── Native Payloads ───────────────────────────────────────────────────────────

inline keel::String formatDurationElem(keel::f64 sec, keel::StringRef fmt);
struct CalDurElemPayload;
inline keel::String formatCalDurElem(const CalDurElemPayload &cd);

struct DatetimeElemPayload : NativePayload
{
    keel::f64 serialDay = 0.0;
    keel::String format;
    keel::String timeZone;

    DatetimeElemPayload() = default;
    DatetimeElemPayload(keel::f64 sd, keel::StringRef fmt = "", keel::StringRef tz = "",
                        keel::Allocator *alloc = nullptr)
        : serialDay(sd)
        , format(keel::String::from(fmt, alloc ? alloc : keel::default_allocator()))
        , timeZone(keel::String::from(tz, alloc ? alloc : keel::default_allocator())) {}

    keel::Arc<NativePayload> clone(keel::Allocator *alloc = nullptr) const override
    {
        return keel::make_arc_in<DatetimeElemPayload>(alloc, serialDay, format.as_ref(), timeZone.as_ref(), alloc);
    }

    keel::f64 asDouble() const override { return serialDay; }

    keel::Arc<NativePayload> fromScalarDouble(keel::f64 v, keel::Allocator *alloc = nullptr) const override
    {
        return keel::make_arc_in<DatetimeElemPayload>(alloc, v, format.as_ref(), timeZone.as_ref(), alloc);
    }

    keel::usize deepBytes() const noexcept override
    {
        return sizeof(keel::f64) + format.size() + timeZone.size();
    }

    keel::String formatDisplay(keel::Allocator *alloc = nullptr) const override
    {
        const bool hasTime = keel::is_finite(serialDay) &&
                             keel::abs(serialDay - keel::floor(serialDay)) > 1e-9;
        return formatDateTimeElem(serialDay, format.as_ref(), hasTime, alloc);
    }
};

struct DurationElemPayload : NativePayload
{
    keel::f64 seconds = 0.0;
    keel::String format = keel::String::from("hh:mm:ss");

    DurationElemPayload() = default;
    DurationElemPayload(keel::f64 sec, keel::StringRef fmt = "hh:mm:ss",
                        keel::Allocator *alloc = nullptr)
        : seconds(sec)
        , format(keel::String::from(fmt, alloc ? alloc : keel::default_allocator())) {}

    keel::Arc<NativePayload> clone(keel::Allocator *alloc = nullptr) const override
    {
        return keel::make_arc_in<DurationElemPayload>(alloc, seconds, format.as_ref(), alloc);
    }

    keel::f64 asDouble() const override { return seconds; }

    keel::Arc<NativePayload> fromScalarDouble(keel::f64 v, keel::Allocator *alloc = nullptr) const override
    {
        return keel::make_arc_in<DurationElemPayload>(alloc, v, format.as_ref(), alloc);
    }

    keel::usize deepBytes() const noexcept override
    {
        return sizeof(keel::f64) + format.size();
    }

    keel::String formatDisplay(keel::Allocator *alloc = nullptr) const override
    {
        keel::String s = formatDurationElem(seconds, format.as_ref());
        if (alloc)
            return keel::String::from(s.as_ref(), alloc);
        return s;
    }
};

struct CalDurElemPayload : NativePayload
{
    keel::i64 months = 0;
    keel::i64 days = 0;
    keel::f64 seconds = 0.0;

    CalDurElemPayload() = default;
    CalDurElemPayload(keel::i64 m, keel::i64 d, keel::f64 s = 0.0)
        : months(m), days(d), seconds(s) {}

    keel::Arc<NativePayload> clone(keel::Allocator *alloc = nullptr) const override
    {
        return keel::make_arc_in<CalDurElemPayload>(alloc, *this);
    }

    keel::usize deepBytes() const noexcept override
    {
        return sizeof(keel::i64) * 2u + sizeof(keel::f64);
    }

    keel::String formatDisplay(keel::Allocator *alloc = nullptr) const override
    {
        keel::String s = formatCalDurElem(*this);
        if (alloc)
            return keel::String::from(s.as_ref(), alloc);
        return s;
    }
};

inline const DatetimeElemPayload *dtElem(const Value &v, keel::usize i = 0u)
{
    const ObjectState *st = numkit::objects::stateAt(v, i);
    return st ? static_cast<const DatetimeElemPayload *>(st->native.get()) : nullptr;
}

inline DatetimeElemPayload *dtElemMut(Value &v, keel::usize i = 0u)
{
    ObjectState *st = numkit::objects::stateMutAt(v, i);
    return st ? static_cast<DatetimeElemPayload *>(st->native.get()) : nullptr;
}

inline const DurationElemPayload *durElem(const Value &v, keel::usize i = 0u)
{
    const ObjectState *st = numkit::objects::stateAt(v, i);
    return st ? static_cast<const DurationElemPayload *>(st->native.get()) : nullptr;
}

inline DurationElemPayload *durElemMut(Value &v, keel::usize i = 0u)
{
    ObjectState *st = numkit::objects::stateMutAt(v, i);
    return st ? static_cast<DurationElemPayload *>(st->native.get()) : nullptr;
}

inline const CalDurElemPayload *calElem(const Value &v, keel::usize i = 0u)
{
    const ObjectState *st = numkit::objects::stateAt(v, i);
    return st ? static_cast<const CalDurElemPayload *>(st->native.get()) : nullptr;
}

inline Value makeDatetimeArray(const Dims &dims, keel::ArrayRef<keel::f64> serialDays,
                               keel::StringRef fmt, keel::StringRef tz,
                               keel::Allocator *mr)
{
    if (!mr)
        mr = keel::default_allocator();
    keel::Array<keel::Arc<ObjectState>> states(mr);
    states.reserve(serialDays.size());
    for (keel::f64 sd : serialDays) {
        auto st = keel::make_arc_in<ObjectState>(mr, mr);
        st->native = keel::make_arc_in<DatetimeElemPayload>(mr, sd, fmt, tz, mr);
        states.push_back(keel::move(st));
    }
    if (dims.numel() == 1u && states.size() == 1u)
        return numkit::objects::create("datetime", keel::move(states[0]), /*isHandle=*/false, mr);
    return numkit::objects::createArray("datetime", dims, keel::move(states), /*isHandle=*/false, mr);
}

inline Value makeDatetimeScalar(keel::f64 sd, keel::StringRef fmt, keel::StringRef tz,
                                keel::Allocator *mr)
{
    return makeDatetimeArray(Dims(1u, 1u), keel::ArrayRef<keel::f64>(&sd, 1u), fmt, tz, mr);
}

inline Value makeDurationArray(const Dims &dims, keel::ArrayRef<keel::f64> secs,
                               keel::StringRef fmt, keel::Allocator *mr)
{
    if (!mr)
        mr = keel::default_allocator();
    keel::Array<keel::Arc<ObjectState>> states(mr);
    states.reserve(secs.size());
    for (keel::f64 s : secs) {
        auto st = keel::make_arc_in<ObjectState>(mr, mr);
        st->native = keel::make_arc_in<DurationElemPayload>(mr, s, fmt, mr);
        states.push_back(keel::move(st));
    }
    if (dims.numel() == 1u && states.size() == 1u)
        return numkit::objects::create("duration", keel::move(states[0]), /*isHandle=*/false, mr);
    return numkit::objects::createArray("duration", dims, keel::move(states), /*isHandle=*/false, mr);
}

inline Value makeDurationScalar(keel::f64 sec, keel::StringRef fmt, keel::Allocator *mr)
{
    return makeDurationArray(Dims(1u, 1u), keel::ArrayRef<keel::f64>(&sec, 1u), fmt, mr);
}

inline Value makeCalDurArray(const Dims &dims, keel::ArrayRef<CalDurElemPayload> items,
                             keel::Allocator *mr)
{
    if (!mr)
        mr = keel::default_allocator();
    keel::Array<keel::Arc<ObjectState>> states(mr);
    states.reserve(items.size());
    for (const auto &it : items) {
        auto st = keel::make_arc_in<ObjectState>(mr, mr);
        st->native = keel::make_arc_in<CalDurElemPayload>(mr, it);
        states.push_back(keel::move(st));
    }
    if (dims.numel() == 1u && states.size() == 1u)
        return numkit::objects::create("calendarDuration", keel::move(states[0]), /*isHandle=*/false, mr);
    return numkit::objects::createArray("calendarDuration", dims, keel::move(states), /*isHandle=*/false, mr);
}

inline keel::String formatDurationElem(keel::f64 sec, keel::StringRef fmt)
{
    if (!keel::is_finite(sec))
        return keel::String::from("NaN");
    if (fmt == "s" || fmt == "sec")
        return keel::format("%g sec", sec);
    if (fmt == "m" || fmt == "min")
        return keel::format("%g min", sec / 60.0);
    if (fmt == "h" || fmt == "hr")
        return keel::format("%g hr", sec / 3600.0);
    if (fmt == "d" || fmt == "day")
        return keel::format("%g days", sec / keel::kSecondsPerDay);
    if (fmt == "y" || fmt == "yr")
        return keel::format("%g yr", sec / keel::kSecondsPerMeanYear);
    const bool neg = sec < 0.0;
    const keel::f64 a = keel::abs(sec);
    const keel::i64 totalMs = keel::as<keel::i64>(keel::round(a * 1000.0));
    const keel::i64 wholeSec = totalMs / 1000;
    const keel::i64 ms = totalMs % 1000;
    const keel::i64 hh = wholeSec / 3600;
    const keel::i64 mm = (wholeSec % 3600) / 60;
    const keel::i64 ss = wholeSec % 60;
    if (ms == 0)
        return keel::format("{}{:02}:{:02}:{:02}", neg ? "-" : "", hh, mm, ss);
    return keel::format("{}{:02}:{:02}:{:02}.{:03}", neg ? "-" : "", hh, mm, ss, ms);
}

inline keel::String formatCalDurElem(const CalDurElemPayload &cd)
{
    keel::String os;
    const keel::i64 y = cd.months / 12;
    const keel::i64 m = cd.months % 12;
    bool any = false;
    if (y != 0) {
        keel::format_into(os, "{}y", y);
        any = true;
    }
    if (m != 0) {
        if (any) os.push_back(' ');
        keel::format_into(os, "{}m", m);
        any = true;
    }
    if (cd.days != 0 || (!any && cd.seconds == 0.0)) {
        if (any) os.push_back(' ');
        keel::format_into(os, "{}d", cd.days);
        any = true;
    }
    if (cd.seconds != 0.0) {
        if (any) os.push_back(' ');
        os.append(formatDurationElem(cd.seconds, "hh:mm:ss").as_ref());
    }
    return os;
}

inline Dims broadcastDims(const Value &a, const Value &b, keel::StringRef fnName)
{
    const keel::usize na = a.isObject() ? numkit::objects::count(a) : a.numel();
    const keel::usize nb = b.isObject() ? numkit::objects::count(b) : b.numel();
    if (na == 1u)
        return b.dims();
    if (nb == 1u)
        return a.dims();
    if (a.dims() == b.dims() || na == nb)
        return a.dims();
    throw Error(
        keel::format("numkit:{}:DimMismatch: Arrays have incompatible sizes for this operation.", fnName).c_str());
}

inline Dims resolveBroadcastDims(keel::ArrayRef<Value> args, keel::usize nPos, keel::StringRef fnName)
{
    Dims d(1u, 1u);
    for (keel::usize k = 0u; k < nPos; ++k) {
        if (!args[k].isNumeric() && !args[k].isLogical())
            throw Error(keel::format("numkit:{}:InvalidInput: Components must be numeric.", fnName).c_str());
        if (args[k].numel() != 1u) {
            if (d.numel() == 1u)
                d = args[k].dims();
            else if (args[k].dims() != d && args[k].numel() != d.numel())
                throw Error(keel::format("numkit:{}:DimMismatch: Arrays have incompatible sizes.", fnName).c_str());
        }
    }
    return d;
}

// ── Cross-TU helpers & class installers ───────────────────────────────────────

keel::f64 parseDateTimeString(keel::StringRef raw, keel::Allocator *mr, keel::StringRef explicitFmt = {});
bool hasNonZeroTime(const Value &self);
Value extractDatetimeComponent(const Value &self, keel::i32 comp, keel::Allocator *mr);
void mutateDatetimeComponent(Value &self, keel::i32 comp, const Value &val);
Value formatDatetimeCharMatrix(const Value &self, keel::StringRef overrideFmt, keel::Allocator *mr);

Value constructDurationFromUnit(const Value &x, keel::f64 scaleSeconds,
                                keel::StringRef defaultFmt, keel::StringRef fnName,
                                keel::Allocator *mr);
Value constructCalDurFromUnit(const Value &x, keel::i64 monthMult, keel::i64 dayMult,
                              keel::StringRef fnName, keel::Allocator *mr);

void attachDatetimeCtorAndProps(BuiltinClass &dt, keel::Allocator *clsAlloc);
void attachDatetimeSetMethods(BuiltinClass &dt, keel::Allocator *clsAlloc);
void attachDatetimeOpsAndMethods(BuiltinClass &dt, keel::Allocator *clsAlloc);

void registerDurationClass(PluginContext &ctx);
void registerCalDurClass(PluginContext &ctx);
void registerDatetimeClass(PluginContext &ctx);

} // namespace numkit::time::detail
