// src/date_parse_fmt.cpp
// datenum, datestr, and datevec over <keel/calendar.h>.

#include "time_internal.hpp"
#include <numkit/value/object.hpp>
#include <numkit/value/cell_ops.hpp>
#include <numkit/value/string_ops.hpp>
#include <numkit/value/coercions.hpp>

namespace numkit::time {

namespace {

keel::f64 serialFromCivilDt(const keel::CivilDateTime &c) noexcept
{
    if (c.is_nat)
        return keel::kNaN;
    return keel::compose_serial_day(
        keel::as<keel::f64>(c.year),
        keel::as<keel::f64>(c.month),
        keel::as<keel::f64>(c.day),
        keel::as<keel::f64>(c.hour),
        keel::as<keel::f64>(c.minute),
        c.second);
}

keel::i32 resolveCentury(const Value &pivotyear)
{
    if (!pivotyear.isUnset() && !pivotyear.isEmpty() && pivotyear.isNumeric())
        return keel::as<keel::i32>((keel::as<keel::i64>(pivotyear.toScalar()) / 100) * 100);
    return detail::currentCentury();
}

} // namespace

Value datenum(const Value &x, keel::ArrayRef<Value> opts, keel::Allocator *mr)
{
    argcheck::checkNargin(1u + opts.size(), 1u, 6u, "datenum");

    if (x.isCell() || (x.isString() && x.numel() > 1u)) {
        const keel::usize n = x.numel();
        Value out = Value::matrix(n, 1u, ValueType::DOUBLE, mr);
        keel::f64 *o = out.dataMut<keel::f64>();
        for (keel::usize i = 0u; i < n; ++i) {
            const Value elem = x.isCell() ? cells::at(x, i)
                                          : Value::fromString(strings::elem(x, i), mr);
            o[i] = datenum(elem, opts, mr).toScalar();
        }
        return out;
    }

    if (x.isText()) {
        const keel::String sOwned = x.toString();
        const keel::StringRef s = sOwned.as_ref();
        keel::String fmtOwned(mr);
        keel::StringRef explicitFmt;
        keel::i32 curCent = detail::currentCentury();
        if (!opts.empty() && opts[0].isText()) {
            fmtOwned = opts[0].toString();
            explicitFmt = fmtOwned.as_ref();
            if (opts.size() >= 2u)
                curCent = resolveCentury(opts[1]);
        } else if (!opts.empty()) {
            curCent = resolveCentury(opts[0]);
        }
        const keel::Optional<keel::CivilDateTime> parsed =
            keel::parse_date_string(s, explicitFmt, curCent);
        if (!parsed.has_value()) {
            if (!explicitFmt.empty())
                throw Error(keel::format("datenum: date string does not match format '{}'", explicitFmt).c_str(),
                            0, 0, "datenum", "", "numkit:datenum:formatMismatch");
            throw Error(keel::format("datenum: could not auto-detect format of date string '{}'", s).c_str(),
                        0, 0, "datenum", "", "numkit:datenum:parseError");
        }
        return Value::scalar(serialFromCivilDt(*parsed), mr);
    }

    if (opts.empty()) {
        const keel::usize rows = x.dims().rows(), cols = x.dims().cols();
        if ((cols == 6u || cols == 3u) && !x.dims().is3D()) {
            keel::ArenaTemp scratch = keel::get_scratch(mr);
            const auto av = coerce::viewDouble(x, scratch);
            Value out = Value::matrix(rows, 1u, ValueType::DOUBLE, mr);
            keel::f64 *o = out.dataMut<keel::f64>();
            for (keel::usize r = 0u; r < rows; ++r) {
                const keel::f64 Y  = av[r];
                const keel::f64 Mo = av[r + rows];
                const keel::f64 D  = av[r + 2u * rows];
                const keel::f64 H  = (cols == 6u) ? av[r + 3u * rows] : 0.0;
                const keel::f64 MI = (cols == 6u) ? av[r + 4u * rows] : 0.0;
                const keel::f64 S  = (cols == 6u) ? av[r + 5u * rows] : 0.0;
                o[r] = keel::compose_serial_day(Y, Mo, D, H, MI, S);
            }
            return out;
        }
        return x;
    }

    const keel::usize totalArgs = 1u + opts.size();
    if (totalArgs != 3u && totalArgs != 6u)
        throw Error("datenum: expected 1, 3, or 6 arguments",
                    0, 0, "datenum", "", "numkit:datenum:invalidArgCount");

    const Value *argPtrs[6] = {&x, nullptr, nullptr, nullptr, nullptr, nullptr};
    for (keel::usize k = 0u; k < opts.size(); ++k)
        argPtrs[k + 1u] = &opts[k];

    keel::usize N = 1u;
    for (keel::usize k = 0u; k < totalArgs; ++k) {
        if (argPtrs[k]->numel() > 1u) {
            if (N > 1u && argPtrs[k]->numel() != N)
                throw Error("datenum: input vector lengths must match",
                            0, 0, "datenum", "", "numkit:datenum:sizeMismatch");
            N = argPtrs[k]->numel();
        }
    }
    if (N == 1u) {
        const keel::f64 h  = (totalArgs == 6u) ? argPtrs[3]->toScalar() : 0.0;
        const keel::f64 mi = (totalArgs == 6u) ? argPtrs[4]->toScalar() : 0.0;
        const keel::f64 s  = (totalArgs == 6u) ? argPtrs[5]->toScalar() : 0.0;
        return Value::scalar(
            keel::compose_serial_day(argPtrs[0]->toScalar(), argPtrs[1]->toScalar(), argPtrs[2]->toScalar(), h, mi, s),
            mr);
    }

    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::ArrayRef<keel::f64> av[6];
    keel::f64 scal[6]{};
    for (keel::usize k = 0u; k < totalArgs; ++k) {
        if (argPtrs[k]->numel() == 1u)
            scal[k] = argPtrs[k]->toScalar();
        else
            av[k] = coerce::viewDouble(*argPtrs[k], scratch);
    }
    auto pick = [&](keel::usize k, keel::usize i) {
        return (argPtrs[k]->numel() == 1u) ? scal[k] : av[k][i];
    };
    Value out = Value::matrix(N, 1u, ValueType::DOUBLE, mr);
    keel::f64 *o = out.dataMut<keel::f64>();
    for (keel::usize i = 0u; i < N; ++i) {
        const keel::f64 h  = (totalArgs == 6u) ? pick(3u, i) : 0.0;
        const keel::f64 mi = (totalArgs == 6u) ? pick(4u, i) : 0.0;
        const keel::f64 s  = (totalArgs == 6u) ? pick(5u, i) : 0.0;
        o[i] = keel::compose_serial_day(pick(0u, i), pick(1u, i), pick(2u, i), h, mi, s);
    }
    return out;
}

Value datestr(const Value &d, const Value &dateform, const Value &pivotyear, keel::Allocator *mr)
{
    if (d.isUnset())
        return datestr(Value::scalar(detail::nowSerialDay(), mr), dateform, pivotyear, mr);

    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Allocator *salloc = scratch.allocator();
    keel::Array<keel::CivilDateTime> dates(salloc);
    const keel::i32 curCent = resolveCentury(pivotyear);

    if (d.isObject() && objects::classNameRef(d) == "datetime") {
        const keel::usize n = objects::count(d);
        if (n == 0u)
            return Value::matrix(0u, 0u, ValueType::CHAR, mr);
        dates.reserve(n);
        for (keel::usize k = 0u; k < n; ++k) {
            const auto *p = detail::dtElem(d, k);
            dates.push_back(keel::decompose_serial_day(p ? p->serialDay : keel::kNaN));
        }
    } else if (d.isCell() || (d.isString() && d.numel() > 1u)) {
        const keel::usize n = d.numel();
        dates.reserve(n);
        for (keel::usize i = 0u; i < n; ++i) {
            const keel::String sOwned = d.isCell() ? cells::at(d, i).toString(salloc)
                                                   : strings::elem(d, i, salloc);
            const auto parsed = keel::parse_date_string(sOwned.as_ref(), "", curCent);
            if (!parsed.has_value())
                throw Error("datestr: could not parse date string (supported: ISO yyyy-mm-dd and dd-mmm-yyyy forms)",
                            0, 0, "datestr", "", "numkit:datestr:parseError");
            dates.push_back(*parsed);
        }
    } else if (d.isText()) {
        const keel::String sOwned = d.toString(salloc);
        const auto parsed = keel::parse_date_string(sOwned.as_ref(), "", curCent);
        if (!parsed.has_value())
            throw Error("datestr: could not parse date string (supported: ISO yyyy-mm-dd and dd-mmm-yyyy forms)",
                        0, 0, "datestr", "", "numkit:datestr:parseError");
        dates.push_back(*parsed);
    } else {
        const auto dv = coerce::viewDouble(d, scratch);
        const keel::usize Rr = d.dims().rows();
        const keel::usize Cc = d.dims().cols();
        if (Cc == 6u && !d.dims().is3D()) {
            dates.reserve(Rr);
            for (keel::usize r = 0u; r < Rr; ++r) {
                keel::CivilDateTime c;
                c.year = keel::as<keel::i64>(dv[0u * Rr + r]);
                c.month = keel::as<keel::i32>(dv[1u * Rr + r]);
                c.day = keel::as<keel::i32>(dv[2u * Rr + r]);
                c.hour = keel::as<keel::i32>(dv[3u * Rr + r]);
                c.minute = keel::as<keel::i32>(dv[4u * Rr + r]);
                c.second = keel::round(dv[5u * Rr + r]);
                dates.push_back(c);
            }
        } else {
            const keel::usize n = d.numel();
            dates.reserve(n);
            for (keel::usize k = 0u; k < n; ++k)
                dates.push_back(keel::decompose_serial_day(dv[k]));
        }
    }

    if (dates.empty())
        throw Error("datestr: empty date input", 0, 0, "datestr", "", "numkit:datestr:emptyInput");

    bool anyTime = false;
    for (const auto &c : dates) {
        if (!c.is_nat && (c.hour != 0 || c.minute != 0 || keel::round_i32(c.second) != 0)) {
            anyTime = true;
            break;
        }
    }

    keel::String fmtOwned(salloc);
    keel::StringRef fmt;
    if (!dateform.isUnset() && !dateform.isEmpty()) {
        if (dateform.isText()) {
            fmtOwned = dateform.toString(salloc);
            fmt = fmtOwned.as_ref();
        } else {
            const keel::i32 code = keel::round_i32(
                dateform.isScalar() ? dateform.toScalar() : coerce::viewDouble(dateform, scratch)[0]);
            fmt = keel::legacy_dateform_pattern(code);
            if (fmt.empty())
                throw Error("datestr: unsupported numeric format code (expected 0-31)",
                            0, 0, "datestr", "", "numkit:datestr:invalidFormatCode");
        }
    } else {
        fmt = anyTime ? keel::StringRef("dd-mmm-yyyy HH:MM:SS") : keel::StringRef("dd-mmm-yyyy");
    }

    if (dates.size() == 1u) {
        const keel::String rendered = keel::format_legacy_datestr(dates[0], fmt, salloc);
        return Value::fromString(rendered.as_ref(), mr);
    }

    keel::Array<keel::String> rowstr(salloc);
    rowstr.reserve(dates.size());
    keel::usize maxW = 0u;
    for (const auto &c : dates) {
        rowstr.push_back(keel::format_legacy_datestr(c, fmt, salloc));
        if (rowstr.back().size() > maxW)
            maxW = rowstr.back().size();
    }
    const keel::usize N = rowstr.size();
    Value Mc = Value::matrix(N, maxW, ValueType::CHAR, mr);
    char *dst = Mc.dataMut<char>();
    keel::fill(dst, dst + N * maxW, ' ');
    for (keel::usize r = 0u; r < N; ++r)
        for (keel::usize c = 0u; c < rowstr[r].size(); ++c)
            dst[c * N + r] = rowstr[r][c];
    return Mc;
}

void datevec(const Value &d, const Value &fmt, const Value &pivotyear,
             keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    keel::Allocator *salloc = scratch.allocator();
    const keel::i32 curCent = resolveCentury(pivotyear);

    Value dv;
    if (d.isText()) {
        const keel::String sOwned = d.toString(salloc);
        keel::String fmtOwned(salloc);
        keel::StringRef explicitFmt;
        if (!fmt.isUnset() && !fmt.isEmpty() && fmt.isText()) {
            fmtOwned = fmt.toString(salloc);
            explicitFmt = fmtOwned.as_ref();
        }
        const auto parsed = keel::parse_date_string(sOwned.as_ref(), explicitFmt, curCent);
        if (!parsed.has_value())
            throw Error("datevec: could not parse date string (supported: explicit format string, or ISO yyyy-mm-dd and dd-mmm-yyyy forms)",
                        0, 0, "datevec", "", "numkit:datevec:parseError");
        dv = Value::matrix(1u, 6u, ValueType::DOUBLE, mr);
        keel::f64 *o = dv.dataMut<keel::f64>();
        o[0] = keel::as<keel::f64>(parsed->year);
        o[1] = keel::as<keel::f64>(parsed->month);
        o[2] = keel::as<keel::f64>(parsed->day);
        o[3] = keel::as<keel::f64>(parsed->hour);
        o[4] = keel::as<keel::f64>(parsed->minute);
        o[5] = parsed->second;
    } else {
        const keel::usize N = d.numel();
        const auto din = coerce::viewDouble(d, scratch);
        dv = Value::matrix(N, 6u, ValueType::DOUBLE, mr);
        keel::f64 *o = dv.dataMut<keel::f64>();
        for (keel::usize i = 0u; i < N; ++i) {
            const keel::f64 sd = din[i];
            if (sd == 0.0) {
                for (keel::usize c = 0u; c < 6u; ++c)
                    o[i + c * N] = 0.0;
            } else {
                const keel::CivilDateTime dt = keel::decompose_serial_day(sd);
                if (dt.is_nat) {
                    for (keel::usize c = 0u; c < 6u; ++c)
                        o[i + c * N] = keel::kNaN;
                } else {
                    o[i + 0u * N] = keel::as<keel::f64>(dt.year);
                    o[i + 1u * N] = keel::as<keel::f64>(dt.month);
                    o[i + 2u * N] = keel::as<keel::f64>(dt.day);
                    o[i + 3u * N] = keel::as<keel::f64>(dt.hour);
                    o[i + 4u * N] = keel::as<keel::f64>(dt.minute);
                    o[i + 5u * N] = dt.second;
                }
            }
        }
    }

    if (outs.empty())
        return;
    if (outs.size() == 1u) {
        outs[0] = keel::move(dv);
        return;
    }
    const keel::usize N = dv.dims().rows();
    const keel::f64 *o = dv.data<keel::f64>();
    const keel::usize nOut = keel::min(outs.size(), keel::usize{6u});
    for (keel::usize c = 0u; c < nOut; ++c) {
        if (N == 1u) {
            outs[c] = Value::scalar(o[c * N], mr);
        } else {
            Value col = Value::matrix(N, 1u, ValueType::DOUBLE, mr);
            keel::f64 *p = col.dataMut<keel::f64>();
            for (keel::usize i = 0u; i < N; ++i)
                p[i] = o[i + c * N];
            outs[c] = keel::move(col);
        }
    }
}

} // namespace numkit::time
