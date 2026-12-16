// src/datetime_components.cpp
// Global date/time component accessors (year, month, day, hour, minute, second, ymd, hms).

#include "time_internal.hpp"
#include <numkit/value/object.hpp>
#include <numkit/value/cell_ops.hpp>
#include <numkit/value/string_ops.hpp>
#include <numkit/value/coercions.hpp>

namespace numkit::time {

namespace {

bool extractSerialDays(const Value &t, const Value &fmtOpt, keel::StringRef fnName,
                       Dims &outDims, keel::Array<keel::f64> &outSerials, keel::Allocator *alloc)
{
    if (t.isObject() && objects::classNameRef(t) == "datetime") {
        outDims = t.dims();
        const keel::usize n = objects::count(t);
        outSerials.resize(n);
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = detail::dtElem(t, i);
            outSerials[i] = p ? p->serialDay : keel::kNaN;
        }
        return true;
    }

    if (t.isNumeric() || t.isLogical()) {
        outDims = t.dims();
        keel::ArenaTemp scratch = keel::get_scratch(alloc);
        const keel::ArrayRef<keel::f64> dv = coerce::viewDouble(t, scratch);
        outSerials.resize(dv.size());
        for (keel::usize i = 0u; i < dv.size(); ++i)
            outSerials[i] = dv[i];
        return false;
    }

    if (t.isText() || t.isCell()) {
        keel::String inFmt(alloc);
        if (!fmtOpt.isUnset()) {
            if (!fmtOpt.isText())
                throw Error(keel::format("{}: format argument must be text", fnName).c_str(),
                            0, 0, fnName, "", keel::format("numkit:{}:invalidFormat", fnName).c_str());
            inFmt = fmtOpt.toString(alloc);
        }
        if (t.isChar()) {
            const keel::usize R = t.dims().rows();
            const keel::usize C = t.dims().cols();
            if (R <= 1u) {
                outDims = Dims(1u, 1u);
                outSerials.resize(1u);
                outSerials[0] = detail::parseDateTimeString(t.toString(alloc).as_ref(), alloc, inFmt.as_ref());
            } else {
                outDims = Dims(R, 1u);
                outSerials.resize(R);
                const keel::ArrayRef<char> cd = t.span<char>();
                for (keel::usize r = 0u; r < R; ++r) {
                    keel::String rowStr(alloc);
                    rowStr.resize(C, ' ');
                    for (keel::usize c = 0u; c < C; ++c)
                        rowStr[c] = cd[c * R + r];
                    outSerials[r] = detail::parseDateTimeString(rowStr.as_ref(), alloc, inFmt.as_ref());
                }
            }
            return false;
        }
        if (t.isString()) {
            outDims = t.dims();
            const keel::usize n = t.numel();
            outSerials.resize(n);
            for (keel::usize i = 0u; i < n; ++i) {
                outSerials[i] = strings::isMissing(t, i)
                                    ? keel::kNaN
                                    : detail::parseDateTimeString(strings::elem(t, i), alloc, inFmt.as_ref());
            }
            return false;
        }
        outDims = t.dims();
        const keel::usize n = t.numel();
        outSerials.resize(n);
        for (keel::usize i = 0u; i < n; ++i) {
            const Value &elem = cells::at(t, i);
            if (!elem.isText())
                throw Error(keel::format("{}: cell input elements must be text", fnName).c_str(),
                            0, 0, fnName, "", keel::format("numkit:{}:invalidInput", fnName).c_str());
            outSerials[i] = (elem.isString() && strings::isMissing(elem, 0u))
                                ? keel::kNaN
                                : detail::parseDateTimeString(elem.toString(alloc).as_ref(), alloc, inFmt.as_ref());
        }
        return false;
    }

    throw Error(keel::format("{}: unsupported input type '{}'", fnName, mtypeName(t.type())).c_str(),
                0, 0, fnName, "", keel::format("numkit:{}:invalidInput", fnName).c_str());
}

Value buildDoubleOutput(const Dims &d, keel::ArrayRef<keel::f64> vals, keel::Allocator *mr)
{
    if (vals.size() == 1u && d.ndim() == 2 && d.rows() == 1u && d.cols() == 1u)
        return Value::scalar(vals[0], mr);
    if (d.isEmpty())
        return Value::forDims(d, ValueType::DOUBLE, mr);
    Value out = Value::forDimsUninit(d, ValueType::DOUBLE, mr);
    keel::f64 *dst = out.dataMut<keel::f64>();
    for (keel::usize i = 0u; i < vals.size(); ++i)
        dst[i] = vals[i];
    return out;
}

template <typename F>
Value evalNumericComponent(const Value &t, const Value &opt, keel::StringRef fnName,
                           bool rejectOptOnDatetime, keel::Allocator *mr, F &&evalCivil)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Allocator *salloc = scratch.allocator();
    Dims d;
    keel::Array<keel::f64> serials(salloc);
    const bool isDt = extractSerialDays(t, opt, fnName, d, serials, salloc);
    if (isDt && rejectOptOnDatetime && !opt.isUnset())
        throw Error(keel::format("{}: unexpected second argument for datetime input", fnName).c_str(),
                    0, 0, fnName, "", keel::format("numkit:{}:tooManyInputs", fnName).c_str());
    keel::Array<keel::f64> vals(salloc);
    vals.resize(serials.size());
    for (keel::usize i = 0u; i < serials.size(); ++i) {
        const keel::CivilDateTime c = keel::decompose_serial_day(serials[i]);
        vals[i] = c.is_nat ? keel::kNaN : evalCivil(c);
    }
    return buildDoubleOutput(d, vals.as_ref(), mr);
}

Value buildNameCell(const Dims &d, keel::ArrayRef<keel::f64> serials,
                    bool isWeekday, bool shortName, keel::Allocator *mr)
{
    Value out;
    const keel::i32 nd = d.ndim();
    if (nd >= 4) {
        keel::usize buf[Dims::kMaxRank];
        for (keel::i32 i = 0; i < nd; ++i) buf[i] = d.dim(i);
        out = cells::createND(buf, nd, mr);
    } else if (nd == 3) {
        out = cells::create3D(d.rows(), d.cols(), d.pages(), mr);
    } else {
        out = cells::create(d.rows(), d.cols(), mr);
    }
    for (keel::usize i = 0u; i < serials.size(); ++i) {
        const keel::CivilDateTime c = keel::decompose_serial_day(serials[i]);
        if (c.is_nat) {
            cells::atMut(out, i) = Value::fromString("", mr);
        } else if (isWeekday) {
            const keel::i32 sun0 = keel::day_of_week_sun0(keel::days_from_civil(c.year, c.month, c.day));
            const keel::StringRef nm = shortName ? keel::weekday_name_short(sun0) : keel::weekday_name_long(sun0);
            cells::atMut(out, i) = Value::fromString(nm, mr);
        } else {
            const keel::StringRef nm = shortName ? keel::month_name_short(c.month) : keel::month_name_long(c.month);
            cells::atMut(out, i) = Value::fromString(nm, mr);
        }
    }
    return out;
}

keel::String requireKindText(const Value &opt, keel::StringRef fnName, keel::Allocator *alloc)
{
    if (!opt.isText())
        throw Error(keel::format("{}: kind flag must be text", fnName).c_str(),
                    0, 0, fnName, "", keel::format("numkit:{}:invalidKind", fnName).c_str());
    keel::String k = opt.toString(alloc);
    k.to_ascii_lower_in_place();
    return k;
}

} // namespace

Value year(const Value &t, const Value &opt, keel::Allocator *mr)
{
    bool gregorian = false;
    if (t.isObject() && objects::classNameRef(t) == "datetime" && !opt.isUnset()) {
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        const keel::String k = requireKindText(opt, "year", scratch.allocator());
        if (k == "gregorian")
            gregorian = true;
        else if (k != "iso")
            throw Error("year: invalid kind; expected 'iso' or 'gregorian'",
                        0, 0, "year", "", "numkit:year:invalidKind");
    }
    return evalNumericComponent(t, opt, "year", false, mr, [gregorian](const keel::CivilDateTime &c) -> keel::f64 {
        const keel::i64 y = (gregorian && c.year <= 0) ? (1 - c.year) : c.year;
        return keel::as<keel::f64>(y);
    });
}

Value month(const Value &t, const Value &opt, keel::Allocator *mr)
{
    if (t.isObject() && objects::classNameRef(t) == "datetime" && !opt.isUnset()) {
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        keel::Allocator *salloc = scratch.allocator();
        const keel::String k = requireKindText(opt, "month", salloc);
        if (k == "name" || k == "shortname") {
            Dims d;
            keel::Array<keel::f64> serials(salloc);
            extractSerialDays(t, opt, "month", d, serials, salloc);
            return buildNameCell(d, serials.as_ref(), false, k == "shortname", mr);
        }
        if (k != "monthofyear")
            throw Error("month: invalid kind; expected 'monthofyear', 'name', or 'shortname'",
                        0, 0, "month", "", "numkit:month:invalidKind");
    }
    return evalNumericComponent(t, opt, "month", false, mr, [](const keel::CivilDateTime &c) -> keel::f64 {
        return keel::as<keel::f64>(c.month);
    });
}

Value day(const Value &t, const Value &opt, keel::Allocator *mr)
{
    enum class DayKind { DayOfMonth, DayOfYear, DayOfWeek, IsoDayOfWeek };
    DayKind kind = DayKind::DayOfMonth;
    if (t.isObject() && objects::classNameRef(t) == "datetime" && !opt.isUnset()) {
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        keel::Allocator *salloc = scratch.allocator();
        const keel::String k = requireKindText(opt, "day", salloc);
        if (k == "name" || k == "shortname") {
            Dims d;
            keel::Array<keel::f64> serials(salloc);
            extractSerialDays(t, opt, "day", d, serials, salloc);
            return buildNameCell(d, serials.as_ref(), true, k == "shortname", mr);
        }
        if (k == "dayofyear")
            kind = DayKind::DayOfYear;
        else if (k == "dayofweek")
            kind = DayKind::DayOfWeek;
        else if (k == "iso-dayofweek")
            kind = DayKind::IsoDayOfWeek;
        else if (k != "dayofmonth")
            throw Error("day: invalid kind; expected 'dayofmonth', 'dayofyear', 'dayofweek', 'iso-dayofweek', 'name', or 'shortname'",
                        0, 0, "day", "", "numkit:day:invalidKind");
    }
    return evalNumericComponent(t, opt, "day", false, mr, [kind](const keel::CivilDateTime &c) -> keel::f64 {
        switch (kind) {
        case DayKind::DayOfYear:
            return keel::as<keel::f64>(keel::day_of_year(c.year, c.month, c.day));
        case DayKind::DayOfWeek:
            return keel::as<keel::f64>(keel::day_of_week_sun0(keel::days_from_civil(c.year, c.month, c.day)) + 1);
        case DayKind::IsoDayOfWeek: {
            const keel::i32 sun0 = keel::day_of_week_sun0(keel::days_from_civil(c.year, c.month, c.day));
            return keel::as<keel::f64>(sun0 == 0 ? 7 : sun0);
        }
        case DayKind::DayOfMonth:
        default:
            return keel::as<keel::f64>(c.day);
        }
    });
}

Value hour(const Value &t, const Value &opt, keel::Allocator *mr)
{
    return evalNumericComponent(t, opt, "hour", true, mr, [](const keel::CivilDateTime &c) -> keel::f64 {
        return keel::as<keel::f64>(c.hour);
    });
}

Value minute(const Value &t, const Value &opt, keel::Allocator *mr)
{
    return evalNumericComponent(t, opt, "minute", true, mr, [](const keel::CivilDateTime &c) -> keel::f64 {
        return keel::as<keel::f64>(c.minute);
    });
}

Value second(const Value &t, const Value &opt, keel::Allocator *mr)
{
    bool secondOfDay = false;
    if (t.isObject() && objects::classNameRef(t) == "datetime" && !opt.isUnset()) {
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        const keel::String k = requireKindText(opt, "second", scratch.allocator());
        if (k == "secondofday")
            secondOfDay = true;
        else if (k != "secondofminute")
            throw Error("second: invalid kind; expected 'secondofminute' or 'secondofday'",
                        0, 0, "second", "", "numkit:second:invalidKind");
    }
    return evalNumericComponent(t, opt, "second", false, mr, [secondOfDay](const keel::CivilDateTime &c) -> keel::f64 {
        if (secondOfDay)
            return keel::as<keel::f64>(c.hour) * 3600.0 + keel::as<keel::f64>(c.minute) * 60.0 + c.second;
        return c.second;
    });
}

void ymd(const Value &t, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (!t.isObject() || objects::classNameRef(t) != "datetime")
        throw Error("ymd: input must be a datetime array",
                    0, 0, "ymd", "", "numkit:ymd:invalidInput");
    if (outs.empty())
        return;
    argcheck::checkNargout(outs.size(), 3u, "ymd");
    outs[0] = detail::extractDatetimeComponent(t, 0, mr);
    if (outs.size() >= 2u) outs[1] = detail::extractDatetimeComponent(t, 1, mr);
    if (outs.size() >= 3u) outs[2] = detail::extractDatetimeComponent(t, 2, mr);
}

void hms(const Value &t, keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    if (outs.empty())
        return;
    argcheck::checkNargout(outs.size(), 3u, "hms");
    if (t.isObject() && objects::classNameRef(t) == "datetime") {
        outs[0] = detail::extractDatetimeComponent(t, 3, mr);
        if (outs.size() >= 2u) outs[1] = detail::extractDatetimeComponent(t, 4, mr);
        if (outs.size() >= 3u) outs[2] = detail::extractDatetimeComponent(t, 5, mr);
        return;
    }
    if (t.isObject() && objects::classNameRef(t) == "duration") {
        const keel::usize n = objects::count(t);
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        keel::Allocator *salloc = scratch.allocator();
        keel::Array<keel::f64> hv(salloc), mv(salloc), sv(salloc);
        hv.resize(n);
        mv.resize(n);
        sv.resize(n);
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = detail::durElem(t, i);
            const keel::f64 sec = p ? p->seconds : 0.0;
            if (!keel::is_finite(sec)) {
                hv[i] = keel::kNaN;
                mv[i] = keel::kNaN;
                sv[i] = keel::kNaN;
            } else {
                const keel::f64 sign = sec < 0.0 ? -1.0 : 1.0;
                const keel::f64 a = keel::abs(sec);
                const keel::f64 hh = keel::floor(a / 3600.0);
                const keel::f64 mm = keel::floor((a - hh * 3600.0) / 60.0);
                const keel::f64 ss = a - hh * 3600.0 - mm * 60.0;
                hv[i] = sign * hh;
                mv[i] = sign * mm;
                sv[i] = sign * ss;
            }
        }
        outs[0] = buildDoubleOutput(t.dims(), hv.as_ref(), mr);
        if (outs.size() >= 2u) outs[1] = buildDoubleOutput(t.dims(), mv.as_ref(), mr);
        if (outs.size() >= 3u) outs[2] = buildDoubleOutput(t.dims(), sv.as_ref(), mr);
        return;
    }
    throw Error("hms: input must be a datetime or duration array",
                0, 0, "hms", "", "numkit:hms:invalidInput");
}

} // namespace numkit::time
