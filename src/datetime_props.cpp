// src/datetime_props.cpp
// datetime properties, component accessors, and conversion methods.

#include "time_internal.hpp"
#include <numkit/value/object.hpp>
#include <numkit/value/cell_ops.hpp>
#include <numkit/value/string_ops.hpp>
#include <numkit/value/coercions.hpp>

namespace numkit::time::detail {

namespace {

Value extractSerialValues(const Value &self, keel::f64 (*xform)(keel::f64), keel::Allocator *mr)
{
    const keel::usize n = numkit::objects::count(self);
    if (n == 1u) {
        const auto *p = dtElem(self, 0u);
        const keel::f64 sd = p ? p->serialDay : keel::kNaN;
        return Value::scalar(keel::is_finite(sd) ? xform(sd) : sd, mr);
    }
    Value out = self.dims().isEmpty()
                    ? Value::forDims(self.dims(), ValueType::DOUBLE, mr)
                    : Value::forDimsUninit(self.dims(), ValueType::DOUBLE, mr);
    for (keel::usize i = 0u; i < n; ++i) {
        const auto *p = dtElem(self, i);
        const keel::f64 sd = p ? p->serialDay : keel::kNaN;
        out.dataMut<keel::f64>()[i] = keel::is_finite(sd) ? xform(sd) : sd;
    }
    return out;
}

keel::f64 idSerial(keel::f64 sd) { return sd; }
keel::f64 toPosix(keel::f64 sd) { return (sd - keel::kSerialDayUnixEpoch) * keel::kSecondsPerDay; }
keel::f64 toMJulian(keel::f64 sd) { return sd + keel::kModifiedJulianDateFromSerial; }
keel::f64 toExcel(keel::f64 sd) { return sd - keel::kExcelSerialOffset; }

} // namespace

bool hasNonZeroTime(const Value &self)
{
    for (keel::usize i = 0u; i < numkit::objects::count(self); ++i) {
        const auto *p = dtElem(self, i);
        if (!p)
            continue;
        const keel::CivilDateTime c = keel::decompose_serial_day(p->serialDay);
        if (!c.is_nat && (c.hour != 0 || c.minute != 0 || keel::abs(c.second) > 1e-6))
            return true;
    }
    return false;
}

Value extractDatetimeComponent(const Value &self, keel::i32 comp, keel::Allocator *mr)
{
    const keel::usize n = numkit::objects::count(self);
    auto compOf = [&](keel::f64 sd) -> keel::f64 {
        const keel::CivilDateTime c = keel::decompose_serial_day(sd);
        if (c.is_nat)
            return keel::kNaN;
        switch (comp) {
        case 0: return keel::as<keel::f64>(c.year);
        case 1: return keel::as<keel::f64>(c.month);
        case 2: return keel::as<keel::f64>(c.day);
        case 3: return keel::as<keel::f64>(c.hour);
        case 4: return keel::as<keel::f64>(c.minute);
        case 5: return c.second;
        case 6: return keel::as<keel::f64>((c.month - 1) / 3 + 1);
        default: return 0.0;
        }
    };
    if (n == 1u) {
        const auto *p = dtElem(self, 0u);
        return Value::scalar(compOf(p ? p->serialDay : keel::kNaN), mr);
    }
    Value out = self.dims().isEmpty()
                    ? Value::forDims(self.dims(), ValueType::DOUBLE, mr)
                    : Value::forDimsUninit(self.dims(), ValueType::DOUBLE, mr);
    keel::f64 *dst = out.dataMut<keel::f64>();
    for (keel::usize i = 0u; i < n; ++i) {
        const auto *p = dtElem(self, i);
        dst[i] = compOf(p ? p->serialDay : keel::kNaN);
    }
    return out;
}

void mutateDatetimeComponent(Value &self, keel::i32 comp, const Value &val)
{
    const keel::usize n = numkit::objects::count(self);
    const keel::usize nv = val.numel();
    if (nv != 1u && nv != n)
        throw Error("numkit:datetime:SizeMismatch: Assigned value must be a scalar or match the datetime array size.");
    keel::ArenaTemp scratch = keel::get_scratch();
    const bool isScal = (nv == 1u);
    const keel::f64 scalarVal = isScal ? val.toScalar() : 0.0;
    const keel::ArrayRef<keel::f64> vv = isScal ? keel::ArrayRef<keel::f64>{} : numkit::coerce::viewDouble(val, scratch);
    for (keel::usize i = 0u; i < n; ++i) {
        auto *p = dtElemMut(self, i);
        if (!p)
            continue;
        const keel::f64 v = isScal ? scalarVal : vv[i];
        const keel::CivilDateTime c = keel::decompose_serial_day(p->serialDay);
        keel::f64 y = keel::as<keel::f64>(c.year);
        keel::f64 m = keel::as<keel::f64>(c.month);
        keel::f64 d = keel::as<keel::f64>(c.day);
        keel::f64 h = keel::as<keel::f64>(c.hour);
        keel::f64 mi = keel::as<keel::f64>(c.minute);
        keel::f64 s = c.second;
        switch (comp) {
        case 0: y = v; break;
        case 1: m = v; break;
        case 2: d = v; break;
        case 3: h = v; break;
        case 4: mi = v; break;
        case 5: s = v; break;
        default: break;
        }
        p->serialDay = keel::compose_serial_day(y, m, d, h, mi, s);
    }
}

Value formatDatetimeCharMatrix(const Value &self, keel::StringRef overrideFmt, keel::Allocator *mr)
{
    const keel::usize n = numkit::objects::count(self);
    const bool anyTime = hasNonZeroTime(self);
    if (n <= 1u) {
        const auto *p = dtElem(self, 0u);
        const keel::StringRef f = !overrideFmt.empty() ? overrideFmt
                                                       : (p ? p->format.as_ref() : keel::StringRef(""));
        return Value::fromString(
            formatDateTimeElem(p ? p->serialDay : keel::kNaN, f, anyTime, mr).as_ref(), mr);
    }
    keel::Array<keel::String> rows(mr);
    rows.reserve(n);
    keel::usize maxW = 0u;
    for (keel::usize i = 0u; i < n; ++i) {
        const auto *p = dtElem(self, i);
        const keel::StringRef f = !overrideFmt.empty() ? overrideFmt
                                                       : (p ? p->format.as_ref() : keel::StringRef(""));
        keel::String row = formatDateTimeElem(p ? p->serialDay : keel::kNaN, f, anyTime, mr);
        maxW = keel::max(maxW, row.size());
        rows.push_back(keel::move(row));
    }
    Value cm = Value::matrix(n, maxW, ValueType::CHAR, mr);
    char *dst = cm.dataMut<char>();
    keel::fill(dst, dst + n * maxW, ' ');
    for (keel::usize r = 0u; r < n; ++r)
        for (keel::usize c = 0u; c < rows[r].size(); ++c)
            dst[c * n + r] = rows[r][c];
    return cm;
}

void attachDatetimeCtorAndProps(BuiltinClass &dt, keel::Allocator *clsAlloc)
{
    for (const keel::StringRef pn : {keel::StringRef("Format"), keel::StringRef("TimeZone"), keel::StringRef("Year"), keel::StringRef("Month"), keel::StringRef("Day"), keel::StringRef("Hour"), keel::StringRef("Minute"), keel::StringRef("Second")})
        dt.propNames.push_back(keel::String(pn, clsAlloc));

    dt.construct = [](keel::ArrayRef<Value> args, CallContext &c) -> Value {
        return datetime(args, allocOf(c));
    };

    dt.propGet = [](const Value &self, keel::StringRef name, Value &out, CallContext &c) -> bool {
        auto *mr = allocOf(c);
        if (name == "Year")   { out = extractDatetimeComponent(self, 0, mr); return true; }
        if (name == "Month")  { out = extractDatetimeComponent(self, 1, mr); return true; }
        if (name == "Day")    { out = extractDatetimeComponent(self, 2, mr); return true; }
        if (name == "Hour")   { out = extractDatetimeComponent(self, 3, mr); return true; }
        if (name == "Minute") { out = extractDatetimeComponent(self, 4, mr); return true; }
        if (name == "Second") { out = extractDatetimeComponent(self, 5, mr); return true; }
        if (name == "Format") {
            const auto *p = dtElem(self, 0u);
            const keel::StringRef f = (p && !p->format.empty()) ? p->format.as_ref() : keel::StringRef("dd-MMM-uuuu");
            out = Value::fromString(f, mr);
            return true;
        }
        if (name == "TimeZone") {
            const auto *p = dtElem(self, 0u);
            out = Value::fromString(p ? p->timeZone.as_ref() : keel::StringRef(""), mr);
            return true;
        }
        return false;
    };

    dt.propSet = [](Value &self, keel::StringRef name, const Value &val, CallContext &) -> bool {
        if (name == "Year")   { mutateDatetimeComponent(self, 0, val); return true; }
        if (name == "Month")  { mutateDatetimeComponent(self, 1, val); return true; }
        if (name == "Day")    { mutateDatetimeComponent(self, 2, val); return true; }
        if (name == "Hour")   { mutateDatetimeComponent(self, 3, val); return true; }
        if (name == "Minute") { mutateDatetimeComponent(self, 4, val); return true; }
        if (name == "Second") { mutateDatetimeComponent(self, 5, val); return true; }
        if (name == "Format") {
            const keel::String f = val.toString();
            for (keel::usize i = 0u; i < numkit::objects::count(self); ++i)
                if (auto *p = dtElemMut(self, i))
                    p->format.assign(f.as_ref());
            return true;
        }
        if (name == "TimeZone") {
            const keel::String tz = val.toString();
            for (keel::usize i = 0u; i < numkit::objects::count(self); ++i)
                if (auto *p = dtElemMut(self, i))
                    p->timeZone.assign(tz.as_ref());
            return true;
        }
        return false;
    };

    auto addGlobalCompMethod = [&](keel::StringRef mname, Value (*fn)(const Value &, const Value &, keel::Allocator *)) {
        dt.methods.put(keel::String(mname, clsAlloc),
                       [fn, mname](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                                   keel::MutArrayRef<Value> outs, CallContext &c) {
            argcheck::checkNargin(args.size(), 0u, 1u, mname);
            argcheck::checkNargout(nargout, 1u, mname);
            outs[0] = fn(self, args.empty() ? Value() : args[0], allocOf(c));
        });
    };
    addGlobalCompMethod("year",   &year);
    addGlobalCompMethod("month",  &month);
    addGlobalCompMethod("day",    &day);
    addGlobalCompMethod("hour",   &hour);
    addGlobalCompMethod("minute", &minute);
    addGlobalCompMethod("second", &second);
    dt.methods.put(keel::String("quarter", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        argcheck::checkNargin(args.size(), 0u, 0u, "quarter");
        argcheck::checkNargout(nargout, 1u, "quarter");
        outs[0] = extractDatetimeComponent(self, 6, allocOf(c));
    });

    dt.methods.put(keel::String("ymd", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        argcheck::checkNargin(args.size(), 0u, 0u, "ymd");
        argcheck::checkNargout(nargout, 3u, "ymd");
        const keel::usize nOut = keel::min<keel::usize>(outs.size(), keel::max<keel::usize>(1u, nargout));
        ymd(self, keel::MutArrayRef<Value>(outs.data(), nOut), allocOf(c));
    });
    dt.methods.put(keel::String("hms", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        argcheck::checkNargin(args.size(), 0u, 0u, "hms");
        argcheck::checkNargout(nargout, 3u, "hms");
        const keel::usize nOut = keel::min<keel::usize>(outs.size(), keel::max<keel::usize>(1u, nargout));
        hms(self, keel::MutArrayRef<Value>(outs.data(), nOut), allocOf(c));
    });

    auto addSerialMethod = [&](keel::StringRef mname, keel::f64 (*xform)(keel::f64)) {
        dt.methods.put(keel::String(mname, clsAlloc),
                       [xform](Value &self, keel::ArrayRef<Value>, keel::usize,
                               keel::MutArrayRef<Value> outs, CallContext &c) {
            outs[0] = extractSerialValues(self, xform, allocOf(c));
        });
    };
    addSerialMethod("datenum", &idSerial);
    addSerialMethod("posixtime", &toPosix);
    addSerialMethod("mjuliandate", &toMJulian);
    addSerialMethod("exceltime", &toExcel);
    dt.methods.put(keel::String("juliandate", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        argcheck::checkNargout(nargout, 1u, "juliandate");
        outs[0] = juliandate(self, args, allocOf(c));
    });
    dt.methods.put(keel::String("yyyymmdd", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        argcheck::checkNargin(args.size(), 0u, 0u, "yyyymmdd");
        argcheck::checkNargout(nargout, 1u, "yyyymmdd");
        outs[0] = yyyymmdd(self, allocOf(c));
    });

    dt.methods.put(keel::String("datevec", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value>, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = numkit::objects::count(self);
        Value dv = Value::matrix(n, 6u, ValueType::DOUBLE, mr);
        keel::f64 *dst = dv.dataMut<keel::f64>();
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = dtElem(self, i);
            const keel::CivilDateTime dtVal = keel::decompose_serial_day(p ? p->serialDay : keel::kNaN);
            if (dtVal.is_nat) {
                for (keel::usize k = 0u; k < 6u; ++k)
                    dst[i + k * n] = keel::kNaN;
            } else {
                dst[i + 0u * n] = keel::as<keel::f64>(dtVal.year);
                dst[i + 1u * n] = keel::as<keel::f64>(dtVal.month);
                dst[i + 2u * n] = keel::as<keel::f64>(dtVal.day);
                dst[i + 3u * n] = keel::as<keel::f64>(dtVal.hour);
                dst[i + 4u * n] = keel::as<keel::f64>(dtVal.minute);
                dst[i + 5u * n] = dtVal.second;
            }
        }
        if (nargout <= 1u) {
            outs[0] = keel::move(dv);
        } else {
            for (keel::usize k = 0u; k < keel::min<keel::usize>(nargout, 6u); ++k) {
                if (n == 1u) {
                    outs[k] = Value::scalar(dst[k * n], mr);
                } else {
                    Value col = Value::matrix(n, 1u, ValueType::DOUBLE, mr);
                    for (keel::usize i = 0u; i < n; ++i)
                        col.dataMut<keel::f64>()[i] = dst[i + k * n];
                    outs[k] = keel::move(col);
                }
            }
        }
    });

    dt.methods.put(keel::String("char", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::String overrideFmt = (!args.empty() && args[0].isText())
                                             ? args[0].toString(mr)
                                             : keel::String(mr);
        outs[0] = formatDatetimeCharMatrix(self, overrideFmt.as_ref(), mr);
    });
    dt.methods.put(keel::String("datestr", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize nargout,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        argcheck::checkNargin(args.size(), 0u, 2u, "datestr");
        argcheck::checkNargout(nargout, 1u, "datestr");
        outs[0] = datestr(self,
                          args.size() >= 1u ? args[0] : Value(),
                          args.size() >= 2u ? args[1] : Value(),
                          allocOf(c));
    });
    dt.methods.put(keel::String("string", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = numkit::objects::count(self);
        const bool anyTime = hasNonZeroTime(self);
        const keel::String overrideFmt = (!args.empty() && args[0].isText())
                                             ? args[0].toString(mr)
                                             : keel::String(mr);
        Value s = numkit::strings::array(self.dims().rows(), self.dims().cols(), mr);
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = dtElem(self, i);
            const keel::StringRef f = !overrideFmt.empty() ? overrideFmt.as_ref()
                                                           : (p ? p->format.as_ref() : keel::StringRef(""));
            numkit::strings::elemSet(s, i, formatDateTimeElem(p ? p->serialDay : keel::kNaN, f, anyTime, mr));
        }
        outs[0] = keel::move(s);
    });
    dt.methods.put(keel::String("cellstr", clsAlloc),
                   [](Value &self, keel::ArrayRef<Value> args, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        auto *mr = allocOf(c);
        const keel::usize n = numkit::objects::count(self);
        const bool anyTime = hasNonZeroTime(self);
        const keel::String overrideFmt = (!args.empty() && args[0].isText())
                                             ? args[0].toString(mr)
                                             : keel::String(mr);
        Value cellOut = numkit::cells::create(self.dims().rows(), self.dims().cols(), mr);
        for (keel::usize i = 0u; i < n; ++i) {
            const auto *p = dtElem(self, i);
            const keel::StringRef f = !overrideFmt.empty() ? overrideFmt.as_ref()
                                                           : (p ? p->format.as_ref() : keel::StringRef(""));
            numkit::cells::atMut(cellOut, i) = Value::fromString(
                formatDateTimeElem(p ? p->serialDay : keel::kNaN, f, anyTime, mr).as_ref(), mr);
        }
        outs[0] = keel::move(cellOut);
    });

    auto dtIsNat = [](Value &self, keel::ArrayRef<Value>, keel::usize,
                      keel::MutArrayRef<Value> outs, CallContext &c) {
        outs[0] = isnat(self, allocOf(c));
    };
    dt.methods.put(keel::String("isnat", clsAlloc), dtIsNat);
    dt.methods.put(keel::String("isnan", clsAlloc), dtIsNat);
    dt.methods.put(keel::String("ismissing", clsAlloc), dtIsNat);
}

} // namespace numkit::time::detail
