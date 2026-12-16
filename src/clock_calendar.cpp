// src/clock_calendar.cpp
// Clock queries, elapsed time, and Gregorian calendar utilities over <keel/calendar.h>.

#include "time_internal.hpp"

#include <keel/process.h>
#include <numkit/value/object.hpp>
#include <numkit/value/coercions.hpp>

namespace numkit::time {

namespace {

Value shiftDateScale(const Value &x, keel::ArrayRef<Value> opts,
                     keel::f64 offset, keel::StringRef fnName,
                     keel::Allocator *mr)
{
    argcheck::checkNargin(1u + opts.size(), 1u, 6u, fnName);
    if (opts.empty()) {
        const keel::usize cols = x.dims().cols();
        if (cols == 6u || cols == 3u) {
            Value s = datenum(x, {}, mr);
            keel::f64 *p = s.dataMut<keel::f64>();
            for (keel::usize i = 0u; i < s.numel(); ++i)
                p[i] += offset;
            return s;
        }
        const keel::usize R = x.dims().rows();
        const keel::usize C = x.dims().cols();
        const keel::usize N = x.numel();
        keel::ArenaTemp scratch = keel::get_scratch(mr);
        const auto xv = coerce::viewDouble(x, scratch);
        if (R == 1u && C == 1u && N == 1u)
            return Value::scalar(xv[0] + offset, mr);
        Value out = x.dims().isEmpty()
                        ? Value::forDims(x.dims(), ValueType::DOUBLE, mr)
                        : Value::forDimsUninit(x.dims(), ValueType::DOUBLE, mr);
        keel::f64 *o = out.dataMut<keel::f64>();
        for (keel::usize i = 0u; i < N; ++i)
            o[i] = xv[i] + offset;
        return out;
    }
    Value s = datenum(x, opts, mr);
    keel::f64 *p = s.dataMut<keel::f64>();
    for (keel::usize i = 0u; i < s.numel(); ++i)
        p[i] += offset;
    return s;
}

keel::i32 weekdaySun0FromSerial(keel::f64 serial) noexcept
{
    const keel::i64 daysSince1970 =
        keel::as<keel::i64>(keel::floor(serial)) - keel::as<keel::i64>(keel::kSerialDayUnixEpoch);
    return keel::day_of_week_sun0(daysSince1970);
}

} // namespace

Value clock(keel::Allocator *mr)
{
    const keel::CalendarTime t = keel::local_time();
    Value out = Value::matrix(1u, 6u, ValueType::DOUBLE, mr);
    keel::f64 *d = out.dataMut<keel::f64>();
    d[0] = keel::as<keel::f64>(t.year);
    d[1] = keel::as<keel::f64>(t.month);
    d[2] = keel::as<keel::f64>(t.day);
    d[3] = keel::as<keel::f64>(t.hour);
    d[4] = keel::as<keel::f64>(t.minute);
    d[5] = keel::as<keel::f64>(t.second) + keel::as<keel::f64>(t.millisecond) / 1000.0;
    return out;
}

Value date(keel::Allocator *mr)
{
    const keel::CalendarTime t = keel::local_time();
    keel::CivilDateTime dt;
    dt.year = t.year;
    dt.month = t.month;
    dt.day = t.day;
    const keel::String s = keel::format_legacy_datestr(dt, "dd-mmm-yyyy", mr ? mr : keel::default_allocator());
    return Value::fromString(s.as_ref(), mr);
}

Value cputime(keel::Allocator *mr)
{
    return Value::scalar(keel::as<keel::f64>(keel::process_cpu_time_ns()) * 1e-9, mr);
}

Value now(keel::Allocator *mr)
{
    return Value::scalar(detail::nowSerialDay(), mr);
}

Value etime(const Value &t2, const Value &t1, keel::Allocator *mr)
{
    if (t2.type() != ValueType::DOUBLE || t1.type() != ValueType::DOUBLE)
        throw Error("etime: inputs must be double date vectors [Y M D H MI S]",
                    0, 0, "etime", "", "numkit:etime:notDouble");
    const keel::usize r2 = t2.dims().rows(), c2 = t2.dims().cols();
    const keel::usize r1 = t1.dims().rows(), c1 = t1.dims().cols();
    if (c2 != 6u || c1 != 6u)
        throw Error("etime: date vectors must have 6 columns [Y M D H MI S]",
                    0, 0, "etime", "", "numkit:etime:invalidDateVector");
    if (r1 != r2 && r1 != 1u && r2 != 1u)
        throw Error("etime: t2 and t1 must have the same number of rows (or one a single row)",
                    0, 0, "etime", "", "numkit:etime:sizeMismatch");
    const keel::usize N = keel::max(r1, r2);

    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const auto v2 = coerce::viewDouble(t2, scratch);
    const auto v1 = coerce::viewDouble(t1, scratch);
    auto comp = [](const keel::ArrayRef<keel::f64> &v, keel::usize nr, keel::usize row, keel::usize col) {
        return v[row + col * nr];
    };

    Value out = Value::matrix(N, 1u, ValueType::DOUBLE, mr);
    keel::f64 *o = out.dataMut<keel::f64>();
    for (keel::usize k = 0u; k < N; ++k) {
        const keel::usize k2 = (r2 == 1u ? 0u : k);
        const keel::usize k1 = (r1 == 1u ? 0u : k);
        const keel::f64 dDay =
            keel::compose_serial_day(comp(v2, r2, k2, 0u), comp(v2, r2, k2, 1u), comp(v2, r2, k2, 2u))
          - keel::compose_serial_day(comp(v1, r1, k1, 0u), comp(v1, r1, k1, 1u), comp(v1, r1, k1, 2u));
        const keel::f64 dH  = comp(v2, r2, k2, 3u) - comp(v1, r1, k1, 3u);
        const keel::f64 dMI = comp(v2, r2, k2, 4u) - comp(v1, r1, k1, 4u);
        const keel::f64 dS  = comp(v2, r2, k2, 5u) - comp(v1, r1, k1, 5u);
        o[k] = keel::kSecondsPerDay * dDay + 3600.0 * dH + 60.0 * dMI + dS;
    }
    return out;
}

Value weeknum(const Value &d, const Value &weekStartVal, const Value &europeanVal, keel::Allocator *mr)
{
    keel::i32 weekStart = 1;
    if (!weekStartVal.isUnset() && !weekStartVal.isEmpty())
        weekStart = keel::as<keel::i32>(weekStartVal.toScalar());
    if (weekStart < 1 || weekStart > 7)
        throw Error("weeknum: WeekStart must be an integer in 1..7 (1=Sunday)",
                    0, 0, "weeknum", "", "numkit:weeknum:invalidWeekStart");
    bool european = false;
    if (!europeanVal.isUnset() && !europeanVal.isEmpty())
        european = (europeanVal.toScalar() != 0.0);

    const Value dNum = d.isText() ? datenum(d, {}, mr) : d;
    if (dNum.isEmpty())
        return Value::forDims(dNum.dims(), ValueType::DOUBLE, mr);

    const keel::usize n = dNum.numel();
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const auto dv = coerce::viewDouble(dNum, scratch);
    Value out = Value::forDimsUninit(dNum.dims(), ValueType::DOUBLE, mr);
    keel::f64 *o = out.dataMut<keel::f64>();
    for (keel::usize i = 0u; i < n; ++i) {
        const keel::f64 serial = dv[i];
        if (!keel::is_finite(serial)) {
            o[i] = keel::kNaN;
            continue;
        }
        const keel::i64 daysSince1970 =
            keel::as<keel::i64>(keel::floor(serial)) - keel::as<keel::i64>(keel::kSerialDayUnixEpoch);
        keel::i64 y = 0;
        keel::i32 m = 1, day = 1;
        keel::civil_from_days(daysSince1970, y, m, day);
        o[i] = keel::as<keel::f64>(keel::week_of_year(y, m, day, weekStart, european));
    }
    return out;
}

Value addtodate(const Value &d, const Value &quantity, const Value &unit, keel::Allocator *mr)
{
    if (!d.isNumeric() || d.isComplex() || d.numel() != 1u)
        throw Error("addtodate: date number must be a real numeric scalar",
                    0, 0, "addtodate", "", "numkit:addtodate:invalidDate");
    if ((!quantity.isNumeric() && !quantity.isLogical()) || quantity.isComplex() || quantity.numel() != 1u)
        throw Error("addtodate: quantity must be a real numeric scalar",
                    0, 0, "addtodate", "", "numkit:addtodate:invalidQuantity");
    if (!unit.isText())
        throw Error("addtodate: unit must be text",
                    0, 0, "addtodate", "", "numkit:addtodate:invalidUnit");

    const keel::f64 serial = d.toScalar();
    const keel::f64 q = quantity.toScalar();
    const keel::String unitStr = unit.toString();
    const keel::StringRef u = unitStr.as_ref();

    keel::f64 result = 0.0;
    if (u.equals_ignore_ascii_case("day")) {
        result = serial + q;
    } else if (u.equals_ignore_ascii_case("hour")) {
        result = serial + q / 24.0;
    } else if (u.equals_ignore_ascii_case("minute")) {
        result = serial + q / 1440.0;
    } else if (u.equals_ignore_ascii_case("second")) {
        result = serial + q / keel::kSecondsPerDay;
    } else if (u.equals_ignore_ascii_case("millisecond")) {
        result = serial + q / 86400000.0;
    } else if (u.equals_ignore_ascii_case("month") || u.equals_ignore_ascii_case("year")) {
        const keel::f64 dayF = keel::floor(serial);
        const keel::f64 frac = serial - dayF;
        const keel::i64 daysSince1970 =
            keel::as<keel::i64>(dayF) - keel::as<keel::i64>(keel::kSerialDayUnixEpoch);
        keel::i64 Y = 0;
        keel::i32 M = 1, D = 1;
        keel::civil_from_days(daysSince1970, Y, M, D);
        const keel::i64 qInt = keel::round_i64(q);
        const keel::i64 deltaMonths = u.equals_ignore_ascii_case("month") ? qInt : (qInt * 12);
        keel::i64 nY = 0;
        keel::i32 nM = 1, nD = 1;
        keel::calendar_add_months(Y, M, D, deltaMonths, nY, nM, nD);
        result = keel::as<keel::f64>(keel::days_from_civil(nY, nM, nD)) + keel::kSerialDayUnixEpoch + frac;
    } else {
        throw Error("addtodate: units must be one of 'year','month','day','hour','minute','second','millisecond'",
                    0, 0, "addtodate", "", "numkit:addtodate:unknownUnit");
    }
    return Value::scalar(result, mr);
}

void weekday(const Value &d, const Value &form, const Value &locale,
             keel::MutArrayRef<Value> outs, keel::Allocator *mr)
{
    bool wantLong = false;
    if (!form.isUnset() && !form.isEmpty()) {
        if (!form.isText())
            throw Error("weekday: format must be 'short' or 'long'",
                        0, 0, "weekday", "", "numkit:weekday:invalidFormat");
        const keel::String fmt = form.toString();
        if (fmt.as_ref().equals_ignore_ascii_case("long"))
            wantLong = true;
        else if (!fmt.as_ref().equals_ignore_ascii_case("short"))
            throw Error("weekday: format must be 'short' or 'long'",
                        0, 0, "weekday", "", "numkit:weekday:invalidFormat");
    }
    if (!locale.isUnset() && !locale.isEmpty()) {
        if (!locale.isText())
            throw Error("weekday: locale must be 'local' or 'en_US'",
                        0, 0, "weekday", "", "numkit:weekday:invalidLocale");
        const keel::String loc = locale.toString();
        if (!loc.as_ref().equals_ignore_ascii_case("local")
            && !loc.as_ref().equals_ignore_ascii_case("en_US")) {
            throw Error("weekday: unsupported locale (expected 'local' or 'en_US')",
                        0, 0, "weekday", "", "numkit:weekday:invalidLocale");
        }
    }

    if (d.isEmpty()) {
        if (!outs.empty())
            outs[0] = Value::forDims(d.dims(), ValueType::DOUBLE, mr);
        if (outs.size() >= 2u)
            outs[1] = Value::matrix(0u, 0u, ValueType::CHAR, mr);
        return;
    }

    Value dNum;
    if (d.isText() || d.isCell()) {
        dNum = datenum(d, {}, mr);
    } else if (d.isNumeric() || d.isLogical()) {
        dNum = d;
    } else {
        throw Error("weekday: input must be a numeric date number or date text",
                    0, 0, "weekday", "", "numkit:weekday:invalidInput");
    }

    const keel::usize N = dNum.numel();
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const auto dv = coerce::viewDouble(dNum, scratch);

    if (!outs.empty()) {
        if (N == 1u) {
            const keel::f64 v = dv[0];
            outs[0] = Value::scalar(
                keel::is_finite(v) ? keel::as<keel::f64>(weekdaySun0FromSerial(v) + 1) : keel::kNaN, mr);
        } else {
            Value idxOut = Value::forDimsUninit(dNum.dims(), ValueType::DOUBLE, mr);
            keel::f64 *o = idxOut.dataMut<keel::f64>();
            for (keel::usize i = 0u; i < N; ++i) {
                const keel::f64 v = dv[i];
                o[i] = keel::is_finite(v) ? keel::as<keel::f64>(weekdaySun0FromSerial(v) + 1) : keel::kNaN;
            }
            outs[0] = keel::move(idxOut);
        }
    }

    if (outs.size() >= 2u) {
        if (N == 1u) {
            const keel::f64 v = dv[0];
            if (!keel::is_finite(v)) {
                outs[1] = Value::fromString("", mr);
                return;
            }
            const keel::i32 sun0 = weekdaySun0FromSerial(v);
            const keel::StringRef name = wantLong ? keel::weekday_name_long(sun0)
                                                  : keel::weekday_name_short(sun0);
            outs[1] = Value::fromString(name, mr);
            return;
        }
        keel::Array<keel::StringRef> names(scratch.allocator());
        names.reserve(N);
        keel::usize maxW = 0u;
        for (keel::usize i = 0u; i < N; ++i) {
            const keel::f64 v = dv[i];
            const keel::StringRef name = keel::is_finite(v)
                ? (wantLong ? keel::weekday_name_long(weekdaySun0FromSerial(v))
                            : keel::weekday_name_short(weekdaySun0FromSerial(v)))
                : keel::StringRef("");
            maxW = keel::max(maxW, name.size());
            names.push_back(name);
        }
        Value cm = Value::matrix(N, maxW, ValueType::CHAR, mr);
        char *dst = cm.dataMut<char>();
        keel::fill(dst, dst + N * maxW, ' ');
        for (keel::usize r = 0u; r < N; ++r)
            for (keel::usize c = 0u; c < names[r].size(); ++c)
                dst[c * N + r] = names[r][c];
        outs[1] = keel::move(cm);
    }
}

Value juliandate(const Value &x, keel::ArrayRef<Value> opts, keel::Allocator *mr)
{
    if (x.isObject() && objects::classNameRef(x) == "datetime") {
        argcheck::checkNargin(1u + opts.size(), 1u, 2u, "juliandate");
        keel::f64 offset = keel::kJulianDateFromSerial;
        if (opts.size() == 1u) {
            if (!opts[0].isText())
                throw Error("juliandate: kind must be 'juliandate' or 'modifiedjuliandate'",
                            0, 0, "juliandate", "", "numkit:juliandate:invalidKind");
            keel::String kind = opts[0].toString();
            kind.to_ascii_lower_in_place();
            if (kind == "juliandate")
                offset = keel::kJulianDateFromSerial;
            else if (kind == "modifiedjuliandate")
                offset = keel::kModifiedJulianDateFromSerial;
            else
                throw Error("juliandate: invalid kind; expected 'juliandate' or 'modifiedjuliandate'",
                            0, 0, "juliandate", "", "numkit:juliandate:invalidKind");
        }
        const keel::usize n = objects::count(x);
        if (n == 1u) {
            const auto *p = detail::dtElem(x, 0u);
            const keel::f64 sd = p ? p->serialDay : keel::kNaN;
            return Value::scalar(keel::is_finite(sd) ? (sd + offset) : keel::kNaN, mr);
        }
        if (x.isEmpty())
            return Value::forDims(x.dims(), ValueType::DOUBLE, mr);
        Value out = Value::forDimsUninit(x.dims(), ValueType::DOUBLE, mr);
        keel::f64 *o = out.dataMut<keel::f64>();
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = detail::dtElem(x, i);
            const keel::f64 sd = p ? p->serialDay : keel::kNaN;
            o[i] = keel::is_finite(sd) ? (sd + offset) : keel::kNaN;
        }
        return out;
    }
    return shiftDateScale(x, opts, keel::kJulianDateFromSerial, "juliandate", mr);
}

Value mjuliandate(const Value &x, keel::ArrayRef<Value> opts, keel::Allocator *mr)
{
    return shiftDateScale(x, opts, keel::kModifiedJulianDateFromSerial, "mjuliandate", mr);
}

Value eomday(const Value &y, const Value &m, keel::Allocator *mr)
{
    auto eomOne = [](keel::f64 yr, keel::f64 mo) -> keel::f64 {
        const keel::i64 yi = keel::as<keel::i64>(yr);
        const keel::i64 mi = keel::as<keel::i64>(mo);
        if (mi < 1 || mi > 12)
            throw Error("eomday: month must be in 1..12",
                        0, 0, "eomday", "", "numkit:eomday:monthOutOfRange");
        return keel::as<keel::f64>(keel::days_in_month(yi, mi));
    };
    const keel::usize ny = y.numel(), nm = m.numel();
    if (ny == 1u && nm == 1u)
        return Value::scalar(eomOne(y.toScalar(), m.toScalar()), mr);
    if (ny != nm && ny != 1u && nm != 1u)
        throw Error("eomday: input dimensions must agree",
                    0, 0, "eomday", "", "numkit:eomday:sizeMismatch");
    const keel::usize N = keel::max(ny, nm);
    const Dims &outDims = (ny > 1u) ? y.dims() : m.dims();
    keel::ArenaTemp scratch = keel::get_scratch(mr);
    const auto yv = (ny == 1u) ? keel::ArrayRef<keel::f64>{} : coerce::viewDouble(y, scratch);
    const auto mv = (nm == 1u) ? keel::ArrayRef<keel::f64>{} : coerce::viewDouble(m, scratch);
    const keel::f64 yScal = (ny == 1u) ? y.toScalar() : 0.0;
    const keel::f64 mScal = (nm == 1u) ? m.toScalar() : 0.0;
    Value out = Value::forDimsUninit(outDims, ValueType::DOUBLE, mr);
    keel::f64 *o = out.dataMut<keel::f64>();
    for (keel::usize i = 0u; i < N; ++i)
        o[i] = eomOne((ny == 1u) ? yScal : yv[i], (nm == 1u) ? mScal : mv[i]);
    return out;
}

Value calendar(const Value &dOrYear, const Value &month, keel::Allocator *mr)
{
    keel::i64 yi = 0;
    keel::i32 mi = 1;
    if (dOrYear.isUnset()) {
        const keel::CalendarTime nowCal = keel::local_time();
        yi = nowCal.year;
        mi = nowCal.month;
    } else if (month.isUnset()) {
        const keel::f64 sd = dOrYear.toScalar();
        if (sd == 0.0 || !keel::is_finite(sd))
            throw Error("calendar: month must be in 1..12",
                        0, 0, "calendar", "", "numkit:calendar:monthOutOfRange");
        const keel::CivilDateTime c = keel::decompose_serial_day(sd);
        yi = c.year;
        mi = c.month;
    } else {
        yi = keel::as<keel::i64>(dOrYear.toScalar());
        mi = keel::as<keel::i32>(month.toScalar());
    }
    if (mi < 1 || mi > 12)
        throw Error("calendar: month must be in 1..12",
                    0, 0, "calendar", "", "numkit:calendar:monthOutOfRange");

    const keel::i32 dim = keel::days_in_month(yi, mi);
    const keel::i32 startCol = keel::day_of_week_sun0(keel::days_from_civil(yi, mi, 1));

    Value out = Value::matrix(6u, 7u, ValueType::DOUBLE, mr);
    keel::f64 *o = out.dataMut<keel::f64>();
    keel::fill(o, o + 42, 0.0);
    keel::i32 day = 1;
    for (keel::i32 col = startCol; col < 7 && day <= dim; ++col)
        o[0 + col * 6] = keel::as<keel::f64>(day++);
    for (keel::i32 row = 1; row < 6 && day <= dim; ++row) {
        for (keel::i32 col = 0; col < 7 && day <= dim; ++col)
            o[row + col * 6] = keel::as<keel::f64>(day++);
    }
    return out;
}

Value yyyymmdd(const Value &d, keel::Allocator *mr)
{
    if (!d.isObject() || objects::classNameRef(d) != "datetime")
        throw Error("yyyymmdd: input must be a datetime array",
                    0, 0, "yyyymmdd", "", "numkit:yyyymmdd:invalidInput");
    auto packOne = [](keel::f64 dval) -> keel::f64 {
        const keel::CivilDateTime c = keel::decompose_serial_day(dval);
        if (c.is_nat)
            return keel::kNaN;
        return keel::as<keel::f64>(c.year * 10000 + c.month * 100 + c.day);
    };
    const keel::usize n = objects::count(d);
    if (n == 1u) {
        const auto *p = detail::dtElem(d, 0u);
        return Value::scalar(packOne(p ? p->serialDay : keel::kNaN), mr);
    }
    if (d.isEmpty())
        return Value::forDims(d.dims(), ValueType::DOUBLE, mr);
    Value out = Value::forDimsUninit(d.dims(), ValueType::DOUBLE, mr);
    keel::f64 *o = out.dataMut<keel::f64>();
    for (keel::usize i = 0u; i < n; ++i) {
        const auto *p = detail::dtElem(d, i);
        o[i] = packOne(p ? p->serialDay : keel::kNaN);
    }
    return out;
}

} // namespace numkit::time
