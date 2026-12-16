// src/datetime_ctor.cpp
// datetime string parsing, constructor, NaT, and predicates.

#include "time_internal.hpp"

#include <numkit/value/dims_args.hpp>
#include <numkit/value/object.hpp>
#include <numkit/value/cell_ops.hpp>
#include <numkit/value/string_ops.hpp>
#include <numkit/value/coercions.hpp>

namespace numkit::time {

namespace detail {

namespace {

keel::String isoFmtToLegacy(keel::StringRef isoFmt, keel::Allocator *alloc)
{
    keel::String out(alloc);
    keel::usize i = 0u;
    while (i < isoFmt.size()) {
        const keel::StringRef sub = isoFmt.substr(i);
        if (sub.starts_with("uuuu")) { out.append("yyyy"); i += 4u; }
        else if (sub.starts_with("uu")) { out.append("yy"); i = i + 2u; }
        else if (sub.starts_with("MMMM")) { out.append("mmmm"); i += 4u; }
        else if (sub.starts_with("MMM")) { out.append("mmm"); i += 3u; }
        else if (sub.starts_with("MM")) { out.append("mm"); i = i + 2u; }
        else if (sub.starts_with("mm")) { out.append("MM"); i = i + 2u; }
        else if (sub.starts_with("ss")) { out.append("SS"); i = i + 2u; }
        else { out.push_back(isoFmt[i++]); }
    }
    return out;
}

keel::f64 serialFromCivilDt(const keel::CivilDateTime &c) noexcept
{
    if (c.is_nat)
        return keel::kNaN;
    return keel::compose_serial_day(
        keel::as<keel::f64>(c.year), keel::as<keel::f64>(c.month), keel::as<keel::f64>(c.day),
        keel::as<keel::f64>(c.hour), keel::as<keel::f64>(c.minute), c.second);
}

} // namespace

keel::f64 parseDateTimeString(keel::StringRef raw, keel::Allocator *mr, keel::StringRef explicitFmt)
{
    const keel::StringRef trimmed = raw.trim();
    if (trimmed.empty() || trimmed.equals_ignore_ascii_case("nat"))
        return keel::kNaN;
    if (trimmed.equals_ignore_ascii_case("now"))
        return nowSerialDay();
    if (trimmed.equals_ignore_ascii_case("today"))
        return keel::floor(nowSerialDay());
    if (trimmed.equals_ignore_ascii_case("yesterday"))
        return keel::floor(nowSerialDay()) - 1.0;
    if (trimmed.equals_ignore_ascii_case("tomorrow"))
        return keel::floor(nowSerialDay()) + 1.0;

    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const keel::i32 curCent = currentCentury();
    if (!explicitFmt.empty()) {
        const keel::String legacyFmt = isoFmtToLegacy(explicitFmt, scratch.allocator());
        if (const auto res = keel::parse_date_string(trimmed, legacyFmt.as_ref(), curCent); res.has_value())
            return serialFromCivilDt(*res);
        if (const auto res = keel::parse_date_string(trimmed, explicitFmt, curCent); res.has_value())
            return serialFromCivilDt(*res);
        throw Error(keel::format("numkit:datetime:ParseError: Unable to parse datetime text '{}' using format '{}'.",
                                 trimmed, explicitFmt).c_str());
    }

    if (const auto res = keel::parse_date_string(trimmed, "", curCent); res.has_value())
        return serialFromCivilDt(*res);

    // Fallback for single-digit Y-M-D or HH:MM without seconds
    auto skipWs = [](keel::StringRef &s) {
        while (!s.empty() && keel::is_ascii_space(s.front())) s.remove_prefix(1u);
    };
    auto readInt = [&](keel::StringRef &s, keel::i32 &out) -> bool {
        skipWs(s);
        keel::usize idx = 0u;
        if (idx < s.size() && (s[idx] == '+' || s[idx] == '-')) ++idx;
        const keel::usize dstart = idx;
        while (idx < s.size() && keel::is_ascii_digit(s[idx])) ++idx;
        if (idx == dstart) return false;
        const auto parsed = keel::parse_i64(s.substr(0u, idx));
        if (!parsed.is_ok()) return false;
        out = keel::as<keel::i32>(parsed.value());
        s.remove_prefix(idx);
        return true;
    };
    auto readChar = [&](keel::StringRef &s, char &out) -> bool {
        skipWs(s);
        if (s.empty()) return false;
        out = s.front();
        s.remove_prefix(1u);
        return true;
    };
    auto readDouble = [&](keel::StringRef &s, keel::f64 &out) -> bool {
        skipWs(s);
        keel::usize idx = 0u;
        if (idx < s.size() && (s[idx] == '+' || s[idx] == '-')) ++idx;
        const keel::usize dstart = idx;
        while (idx < s.size() && keel::is_ascii_digit(s[idx])) ++idx;
        if (idx < s.size() && s[idx] == '.') {
            ++idx;
            while (idx < s.size() && keel::is_ascii_digit(s[idx])) ++idx;
        }
        if (idx == dstart || (idx == dstart + 1u && s[dstart] == '.')) return false;
        const auto parsed = keel::parse_f64(s.substr(0u, idx));
        if (!parsed.is_ok()) return false;
        out = parsed.value();
        s.remove_prefix(idx);
        return true;
    };

    keel::i32 y = 0, m = 0, d = 0, hh = 0, mi = 0;
    keel::f64 sec = 0.0;
    char sep1 = 0, sep2 = 0;
    keel::StringRef p = trimmed;
    if (readInt(p, y) && readChar(p, sep1) && readInt(p, m) && readChar(p, sep2) && readInt(p, d)
        && (sep1 == '-' || sep1 == '/') && sep1 == sep2 && y >= 1000) {
        skipWs(p);
        if (!p.empty()) {
            if (p.front() == 'T' || p.front() == 't') p.remove_prefix(1u);
            char c1 = 0, c2 = 0;
            if (readInt(p, hh) && readChar(p, c1) && readInt(p, mi)) {
                if (readChar(p, c2))
                    keel::discard(readDouble(p, sec));
            }
        }
        return keel::compose_serial_day(
            keel::as<keel::f64>(y), keel::as<keel::f64>(m), keel::as<keel::f64>(d),
            keel::as<keel::f64>(hh), keel::as<keel::f64>(mi), sec);
    }
    throw Error(keel::format("numkit:datetime:ParseError: Unable to parse datetime text '{}'.", trimmed).c_str());
}

} // namespace detail

Value datetime(keel::ArrayRef<Value> args, keel::Allocator *mr)
{
    keel::String fmt(mr), inFmt(mr), convFrom(mr), tz(mr);
    keel::usize nPos = args.size();
    while (nPos >= 2u && args[nPos - 2u].isText()) {
        keel::String kl = args[nPos - 2u].toString();
        kl.to_ascii_lower_in_place();
        if (kl == "format") { fmt = args[nPos - 1u].toString(); nPos -= 2u; }
        else if (kl == "inputformat") { inFmt = args[nPos - 1u].toString(); nPos -= 2u; }
        else if (kl == "convertfrom") {
            convFrom = args[nPos - 1u].toString();
            convFrom.to_ascii_lower_in_place();
            nPos -= 2u;
        }
        else if (kl == "timezone") { tz = args[nPos - 1u].toString(); nPos -= 2u; }
        else { break; }
    }

    if (nPos == 0u)
        return detail::makeDatetimeScalar(detail::nowSerialDay(), fmt.as_ref(), tz.as_ref(), mr);

    if (nPos == 1u && args[0].isObject() && objects::classNameRef(args[0]) == "datetime") {
        const keel::usize n = objects::count(args[0]);
        keel::Array<keel::f64> sds(mr);
        sds.resize(n);
        keel::String f0 = fmt.clone();
        keel::String tz0 = tz.clone();
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = detail::dtElem(args[0], i);
            sds[i] = p ? p->serialDay : keel::kNaN;
            if (i == 0u && p) {
                if (f0.empty()) f0.assign(p->format.as_ref());
                if (tz0.empty()) tz0.assign(p->timeZone.as_ref());
            }
        }
        return detail::makeDatetimeArray(args[0].dims(), sds.as_ref(), f0.as_ref(), tz0.as_ref(), mr);
    }

    if (!convFrom.empty()) {
        if (nPos != 1u || (!args[0].isNumeric() && !args[0].isLogical()))
            throw Error("numkit:datetime:InvalidConvertFrom: Expected a single numeric input with 'ConvertFrom'.");
        const Value &x = args[0];
        const keel::usize n = x.numel();
        keel::Array<keel::f64> sds(mr);
        sds.resize(n);
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        const keel::ArrayRef<keel::f64> xv = coerce::viewDouble(x, scratch);
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::f64 v = xv[i];
            if (!keel::is_finite(v)) {
                sds[i] = keel::kNaN;
            } else if (convFrom == "datenum") {
                sds[i] = v;
            } else if (convFrom == "posixtime" || convFrom == "posix" || convFrom == "epochtime") {
                sds[i] = keel::kSerialDayUnixEpoch + v / keel::kSecondsPerDay;
            } else if (convFrom == "juliandate") {
                sds[i] = v - keel::kJulianDateFromSerial;
            } else if (convFrom == "mjuliandate") {
                sds[i] = v - keel::kModifiedJulianDateFromSerial;
            } else if (convFrom == "excel") {
                sds[i] = v + keel::kExcelSerialOffset;
            } else if (convFrom == "yyyymmdd") {
                const keel::i64 iv = keel::round_i64(v);
                sds[i] = keel::compose_serial_day(
                    keel::as<keel::f64>(iv / 10000),
                    keel::as<keel::f64>((iv / 100) % 100),
                    keel::as<keel::f64>(iv % 100));
            } else {
                throw Error(keel::format("numkit:datetime:UnknownConvertFrom: Unsupported ConvertFrom type '{}'.", convFrom).c_str());
            }
        }
        return detail::makeDatetimeArray(x.dims(), sds.as_ref(), fmt.as_ref(), tz.as_ref(), mr);
    }

    if ((nPos == 1u || nPos == 2u) && (args[0].isText() || args[0].isCell())) {
        if (nPos == 2u && inFmt.empty() && args[1].isText())
            inFmt = args[1].toString();
        if (args[0].isChar()) {
            const keel::usize R = args[0].dims().rows();
            const keel::usize C = args[0].dims().cols();
            if (R <= 1u) {
                const keel::f64 sd = detail::parseDateTimeString(args[0].toString(), mr, inFmt.as_ref());
                return detail::makeDatetimeScalar(sd, fmt.as_ref(), tz.as_ref(), mr);
            }
            keel::Array<keel::f64> sds(mr);
            sds.resize(R);
            const keel::ArrayRef<char> cd = args[0].span<char>();
            for (keel::usize r = 0u; r < R; ++r) {
                keel::String rowStr(mr);
                rowStr.resize(C, ' ');
                for (keel::usize c = 0u; c < C; ++c)
                    rowStr[c] = cd[c * R + r];
                sds[r] = detail::parseDateTimeString(rowStr.as_ref(), mr, inFmt.as_ref());
            }
            return detail::makeDatetimeArray(Dims(R, 1u), sds.as_ref(), fmt.as_ref(), tz.as_ref(), mr);
        }
        if (args[0].isString()) {
            const keel::usize n = args[0].numel();
            keel::Array<keel::f64> sds(mr);
            sds.resize(n);
            for (keel::usize i = 0u; i < n; ++i) {
                sds[i] = strings::isMissing(args[0], i)
                             ? keel::kNaN
                             : detail::parseDateTimeString(strings::elem(args[0], i), mr, inFmt.as_ref());
            }
            return detail::makeDatetimeArray(args[0].dims(), sds.as_ref(), fmt.as_ref(), tz.as_ref(), mr);
        }
        if (args[0].isCell()) {
            const keel::usize n = args[0].numel();
            keel::Array<keel::f64> sds(mr);
            sds.resize(n);
            for (keel::usize i = 0u; i < n; ++i) {
                const Value &elem = cells::at(args[0], i);
                if (!elem.isText())
                    throw Error("numkit:datetime:InvalidCellElement: Cell elements passed to datetime must be text.");
                sds[i] = (elem.isString() && strings::isMissing(elem, 0u))
                             ? keel::kNaN
                             : detail::parseDateTimeString(elem.toString(), mr, inFmt.as_ref());
            }
            return detail::makeDatetimeArray(args[0].dims(), sds.as_ref(), fmt.as_ref(), tz.as_ref(), mr);
        }
    }

    if (nPos == 1u && args[0].isNumeric()) {
        const keel::usize R = args[0].dims().rows();
        const keel::usize C = args[0].dims().cols();
        if (R == 0u && C == 0u)
            return detail::makeDatetimeArray(Dims(R, C), keel::ArrayRef<keel::f64>{}, fmt.as_ref(), tz.as_ref(), mr);
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        const keel::ArrayRef<keel::f64> av = coerce::viewDouble(args[0], scratch);
        if (C != 3u && C != 6u)
            throw Error("numkit:datetime:InvalidDatevecSize: Numeric matrix input to datetime must have 3 or 6 columns.");
        keel::Array<keel::f64> sds(mr);
        sds.resize(R);
        for (keel::usize r = 0u; r < R; ++r) {
            const keel::f64 h = (C == 6u) ? av[r + 3u * R] : 0.0;
            const keel::f64 mi = (C == 6u) ? av[r + 4u * R] : 0.0;
            const keel::f64 s = (C == 6u) ? av[r + 5u * R] : 0.0;
            sds[r] = keel::compose_serial_day(av[r], av[r + R], av[r + 2u * R], h, mi, s);
        }
        return detail::makeDatetimeArray(Dims(R, 1u), sds.as_ref(), fmt.as_ref(), tz.as_ref(), mr);
    }

    if (nPos == 3u || nPos == 6u || nPos == 7u) {
        Dims outDims(1u, 1u);
        for (keel::usize k = 0u; k < nPos; ++k) {
            if (!args[k].isNumeric() && !args[k].isLogical())
                throw Error("numkit:datetime:NonNumericComponent: Date/time components must be numeric.");
            if (args[k].numel() != 1u) {
                if (outDims.numel() == 1u) outDims = args[k].dims();
                else if (args[k].dims() != outDims && args[k].numel() != outDims.numel())
                    throw Error("numkit:datetime:ComponentSizeMismatch: Date/time component arrays must be the same size or scalar.");
            }
        }
        const keel::usize n = outDims.numel();
        keel::Array<keel::f64> sds(mr);
        sds.resize(n);
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        keel::ArrayRef<keel::f64> argViews[7];
        keel::f64 argScalars[7] = {};
        bool argIsScalar[7] = {};
        for (keel::usize k = 0u; k < nPos; ++k) {
            if (args[k].numel() == 1u) {
                argIsScalar[k] = true;
                argScalars[k] = args[k].toScalar();
            } else {
                argViews[k] = coerce::viewDouble(args[k], scratch);
            }
        }
        auto elem = [&](keel::usize k, keel::usize idx) -> keel::f64 {
            return argIsScalar[k] ? argScalars[k] : argViews[k][idx];
        };
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::f64 h  = (nPos >= 6u) ? elem(3u, i) : 0.0;
            const keel::f64 mi = (nPos >= 6u) ? elem(4u, i) : 0.0;
            const keel::f64 s  = (nPos >= 6u) ? elem(5u, i) : 0.0;
            const keel::f64 ms = (nPos == 7u) ? elem(6u, i) : 0.0;
            sds[i] = keel::compose_serial_day(elem(0u, i), elem(1u, i), elem(2u, i), h, mi, s + ms * 0.001);
        }
        return detail::makeDatetimeArray(outDims, sds.as_ref(), fmt.as_ref(), tz.as_ref(), mr);
    }

    throw Error("numkit:datetime:InvalidSyntax: Unsupported arguments to datetime constructor.");
}

Value NaT(keel::ArrayRef<Value> args, keel::Allocator *mr)
{
    argcheck::checkNargin(args.size(), 0u, 4u, "NaT");
    keel::usize r = 1u, c = 1u;
    if (args.size() == 1u && !args[0].isText()) {
        if (args[0].isEmpty()) {
            r = 0u;
            c = 0u;
        } else if (args[0].numel() == 1u) {
            r = c = argcheck::arrayDim(args[0], "NaT");
        } else {
            argcheck::arrayDimReal(args[0], "NaT");
            keel::ArenaTemp scratch = keel::get_scratch(mr);
            const keel::ArrayRef<keel::f64> dv = coerce::viewDouble(args[0], scratch);
            r = argcheck::arrayDim(dv[0], "NaT");
            c = argcheck::arrayDim(dv[1], "NaT");
        }
    } else if (args.size() >= 2u && !args[0].isText() && !args[1].isText()) {
        r = argcheck::arrayDim(args[0], "NaT");
        c = argcheck::arrayDim(args[1], "NaT");
    }
    keel::Array<keel::f64> nats(mr);
    nats.assign(r * c, keel::kNaN);
    return detail::makeDatetimeArray(Dims(r, c), nats.as_ref(), "", "", mr);
}

Value isdatetime(const Value &x, keel::Allocator *mr)
{
    return Value::logicalScalar(x.isObject() && objects::classNameRef(x) == "datetime", mr);
}

Value isnat(const Value &x, keel::Allocator *mr)
{
    if (!x.isObject() || objects::classNameRef(x) != "datetime")
        return Value::logicalScalar(false, mr);
    const keel::usize n = objects::count(x);
    if (n == 1u) {
        const auto *p = detail::dtElem(x, 0u);
        return Value::logicalScalar(!p || !keel::is_finite(p->serialDay), mr);
    }
    Value out = x.dims().isEmpty()
                    ? Value::forDims(x.dims(), ValueType::LOGICAL, mr)
                    : Value::forDimsUninit(x.dims(), ValueType::LOGICAL, mr);
    keel::u8 *dst = out.logicalSpanMut().data();
    for (keel::usize i = 0u; i < n; ++i) {
        const auto *p = detail::dtElem(x, i);
        dst[i] = (!p || !keel::is_finite(p->serialDay)) ? 1u : 0u;
    }
    return out;
}

Value datetimeEmpty(keel::ArrayRef<Value> args, keel::Allocator *mr)
{
    Dims d(keel::usize{0u}, keel::usize{0u});
    if (!args.empty()) {
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        keel::Array<keel::usize> dims = parseDimsArgsND(args, "datetime.empty", scratch.allocator());
        stripTrailingOnes(dims);
        d = Dims(dims.data(), keel::as<keel::i32>(dims.size()));
    }
    if (d.numel() != 0u)
        throw Error("datetime.empty: at least one dimension must be 0",
                    0, 0, "datetime.empty", "", "numkit:datetime:emptyNonZero");
    return detail::makeDatetimeArray(d, keel::ArrayRef<keel::f64>{}, "", "", mr);
}

} // namespace numkit::time
