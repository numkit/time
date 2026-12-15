// tests/cpp_api_test.cpp
// Engine-free C++20 Value library and LitePluginContext tests for <numkit/time.hpp>.

#include <numkit/sys/lite_context.hpp>
#include <numkit/time.hpp>
#include <numkit/value/error.hpp>
#include <numkit/value/subscripts.hpp>
#include <numkit/value/object.hpp>

#include <keel/array.h>
#include <keel/core.h>
#include <keel/ref.h>
#include <keel/string.h>

#include <gtest/gtest.h>

namespace nkt = numkit::time;
using numkit::Value;

TEST(TimeCppApiTest, ClockDateNowAndCputime)
{
    const Value clk = nkt::clock();
    EXPECT_EQ(clk.dims().rows(), 1u);
    EXPECT_EQ(clk.dims().cols(), 6u);
    EXPECT_GE(clk.data<keel::f64>()[0], 2020.0);

    const Value dStr = nkt::date();
    EXPECT_TRUE(dStr.isChar());
    EXPECT_EQ(dStr.numel(), 11u);

    const Value nVal = nkt::now();
    EXPECT_TRUE(nVal.isScalar());
    EXPECT_GT(nVal.toScalar(), 737000.0);

    const Value cpu = nkt::cputime();
    EXPECT_TRUE(cpu.isScalar());
    EXPECT_GE(cpu.toScalar(), 0.0);
}

TEST(TimeCppApiTest, DatenumDatestrDatevecAndEtime)
{
    const Value dnIso = nkt::datenum(Value::fromString("2026-01-15"));
    Value ymdArgs[2] = {Value::scalar(1.0), Value::scalar(15.0)};
    const Value dnComp = nkt::datenum(Value::scalar(2026.0), keel::ArrayRef<Value>(ymdArgs, 2u));
    EXPECT_DOUBLE_EQ(dnIso.toScalar(), dnComp.toScalar());

    Value fmtOpt[1] = {Value::fromString("dd/mm/yyyy")};
    const Value dnFmt = nkt::datenum(Value::fromString("15/01/2026"), keel::ArrayRef<Value>(fmtOpt, 1u));
    EXPECT_DOUBLE_EQ(dnFmt.toScalar(), dnIso.toScalar());

    const Value dsDefault = nkt::datestr(dnIso);
    EXPECT_EQ(dsDefault.toString().as_ref(), "15-Jan-2026");

    const Value dsCode29 = nkt::datestr(dnIso, Value::scalar(29.0));
    EXPECT_EQ(dsCode29.toString().as_ref(), "2026-01-15");

    const Value dvMat = nkt::datevec(Value::fromString("2026-01-15 08:30:45"));
    EXPECT_EQ(dvMat.dims().rows(), 1u);
    EXPECT_EQ(dvMat.dims().cols(), 6u);
    EXPECT_DOUBLE_EQ(numkit::doubleElem(dvMat, 0u, 0u), 2026.0);
    EXPECT_DOUBLE_EQ(numkit::doubleElem(dvMat, 0u, 1u), 1.0);
    EXPECT_DOUBLE_EQ(numkit::doubleElem(dvMat, 0u, 2u), 15.0);
    EXPECT_DOUBLE_EQ(numkit::doubleElem(dvMat, 0u, 3u), 8.0);
    EXPECT_DOUBLE_EQ(numkit::doubleElem(dvMat, 0u, 4u), 30.0);
    EXPECT_DOUBLE_EQ(numkit::doubleElem(dvMat, 0u, 5u), 45.0);

    auto [yr, mo, dy, hr, mi, sc] = nkt::datevec<6>(dnIso);
    EXPECT_DOUBLE_EQ(yr.toScalar(), 2026.0);
    EXPECT_DOUBLE_EQ(mo.toScalar(), 1.0);
    EXPECT_DOUBLE_EQ(dy.toScalar(), 15.0);
    EXPECT_DOUBLE_EQ(hr.toScalar(), 0.0);
    EXPECT_DOUBLE_EQ(mi.toScalar(), 0.0);
    EXPECT_DOUBLE_EQ(sc.toScalar(), 0.0);

    Value t1 = Value::matrix(1u, 6u);
    Value t2 = Value::matrix(1u, 6u);
    const keel::f64 v1[6] = {2026.0, 1.0, 15.0, 10.0, 0.0, 0.0};
    const keel::f64 v2[6] = {2026.0, 1.0, 16.0, 10.0, 1.0, 30.0};
    for (keel::usize k = 0u; k < 6u; ++k) {
        t1.dataMut<keel::f64>()[k] = v1[k];
        t2.dataMut<keel::f64>()[k] = v2[k];
    }
    const Value elapsed = nkt::etime(t2, t1);
    EXPECT_DOUBLE_EQ(elapsed.toScalar(), 86490.0);
}

TEST(TimeCppApiTest, WeeknumWeekdayAddtodateEomdayCalendarAndScales)
{
    const Value dn = nkt::datenum(Value::fromString("2026-01-15")); // Thursday
    auto [wdNum, wdShort] = nkt::weekday<2>(dn);
    EXPECT_DOUBLE_EQ(wdNum.toScalar(), 5.0);
    EXPECT_EQ(wdShort.toString().as_ref(), "Thu");

    auto [wdNum2, wdLong] = nkt::weekday<2>(dn, Value::fromString("long"));
    EXPECT_DOUBLE_EQ(wdNum2.toScalar(), 5.0);
    EXPECT_EQ(wdLong.toString().as_ref(), "Thursday");

    auto [wdEmpty, wsEmpty] = nkt::weekday<2>(Value::matrix(0u, 0u));
    EXPECT_EQ(wdEmpty.numel(), 0u);
    EXPECT_EQ(wsEmpty.numel(), 0u);

    // Weeknum: 2026-01-01 is Thursday -> week 1 in standard and ISO
    const Value jan1 = nkt::datenum(Value::fromString("2026-01-01"));
    EXPECT_DOUBLE_EQ(nkt::weeknum(jan1).toScalar(), 1.0);
    EXPECT_DOUBLE_EQ(nkt::weeknum(jan1, Value::scalar(2.0), Value::scalar(1.0)).toScalar(), 1.0);

    // addtodate: Jan 31 + 1 month -> Feb 28 (non-leap 2026); yyyymmdd expects datetime
    const Value jan31 = nkt::datenum(Value::fromString("2026-01-31"));
    const Value feb28 = nkt::addtodate(jan31, Value::scalar(1.0), Value::fromString("month"));
    const Value feb28Args[3] = {feb28, Value::fromString("ConvertFrom"), Value::fromString("datenum")};
    const Value feb28Dt = nkt::datetime(keel::ArrayRef<Value>(feb28Args, 3u));
    EXPECT_DOUBLE_EQ(nkt::yyyymmdd(feb28Dt).toScalar(), 20260228.0);

    // eomday: leap vs non-leap
    EXPECT_DOUBLE_EQ(nkt::eomday(Value::scalar(2024.0), Value::scalar(2.0)).toScalar(), 29.0);
    EXPECT_DOUBLE_EQ(nkt::eomday(Value::scalar(2026.0), Value::scalar(2.0)).toScalar(), 28.0);

    // calendar(2026, 1): Jan 1 is Thursday (0-based col 4, row 0)
    const Value cal = nkt::calendar(Value::scalar(2026.0), Value::scalar(1.0));
    EXPECT_EQ(cal.dims().rows(), 6u);
    EXPECT_EQ(cal.dims().cols(), 7u);
    EXPECT_DOUBLE_EQ(numkit::doubleElem(cal, 0u, 3u), 0.0);
    EXPECT_DOUBLE_EQ(numkit::doubleElem(cal, 0u, 4u), 1.0);
    EXPECT_DOUBLE_EQ(numkit::doubleElem(cal, 4u, 6u), 31.0);

    // juliandate & mjuliandate
    const Value jd = nkt::juliandate(dn);
    const Value mjd = nkt::mjuliandate(dn);
    EXPECT_DOUBLE_EQ(jd.toScalar() - dn.toScalar(), 1721058.5);
    EXPECT_DOUBLE_EQ(mjd.toScalar() - dn.toScalar(), -678942.0);
}

TEST(TimeCppApiTest, DatetimeDurationAndCalDurCppAndLiteContext)
{
    numkit::sys::LitePluginContext ctx;
    nkt::install(ctx);

    EXPECT_TRUE(ctx.hasFunction("time", "datenum"));
    EXPECT_TRUE(ctx.hasFunction("", "datenum"));
    EXPECT_TRUE(ctx.hasFunction("", "datetime"));
    EXPECT_TRUE(ctx.hasFunction("", "duration"));
    EXPECT_TRUE(ctx.hasFunction("", "calendarDuration"));
    EXPECT_FALSE(ctx.hasFunction("", "tic"));
    EXPECT_FALSE(ctx.hasFunction("", "toc"));
    EXPECT_FALSE(ctx.hasFunction("", "pause"));

    Value dtArgs[3] = {Value::scalar(2026.0), Value::scalar(1.0), Value::scalar(31.0)};
    const Value dt1 = nkt::datetime(keel::ArrayRef<Value>(dtArgs, 3u));
    EXPECT_TRUE(nkt::isdatetime(dt1).toBool());
    EXPECT_FALSE(nkt::isnat(dt1).toBool());
    EXPECT_EQ(ctx.formatValue(dt1).as_ref(), "31-Jan-2026");

    const Value d5 = nkt::days(Value::scalar(5.0));
    EXPECT_TRUE(nkt::isduration(d5).toBool());
    EXPECT_DOUBLE_EQ(nkt::hours(d5).toScalar(), 120.0);

    const Value cm1 = nkt::calmonths(Value::scalar(1.0));
    EXPECT_TRUE(nkt::iscalendarduration(cm1).toBool());

    Value plusArgs[2] = {dt1, cm1};
    Value dtNext;
    ctx.invoke("", "plus", keel::ArrayRef<Value>(plusArgs, 2u), 1u, keel::MutArrayRef<Value>(&dtNext, 1u));
    EXPECT_EQ(ctx.formatValue(dtNext).as_ref(), "28-Feb-2026");

    Value diffArgs[2] = {dtNext, dt1};
    Value durDiff;
    ctx.invoke("", "minus", keel::ArrayRef<Value>(diffArgs, 2u), 1u, keel::MutArrayRef<Value>(&durDiff, 1u));
    EXPECT_TRUE(nkt::isduration(durDiff).toBool());
    EXPECT_DOUBLE_EQ(nkt::days(durDiff).toScalar(), 28.0);

    Value betArgs[2] = {dt1, dtNext};
    Value calBet;
    ctx.invoke("", "between", keel::ArrayRef<Value>(betArgs, 2u), 1u, keel::MutArrayRef<Value>(&calBet, 1u));
    EXPECT_TRUE(nkt::iscalendarduration(calBet).toBool());
    EXPECT_DOUBLE_EQ(nkt::calmonths(calBet).toScalar(), 1.0);

    Value linArgs[3] = {dt1, dtNext, Value::scalar(4.0)};
    Value linOut;
    ctx.invoke("", "linspace", keel::ArrayRef<Value>(linArgs, 3u), 1u, keel::MutArrayRef<Value>(&linOut, 1u));
    EXPECT_EQ(numkit::objects::count(linOut), 4u);

    Value natArgs[2] = {Value::scalar(1.0), Value::scalar(2.0)};
    const Value nats = nkt::NaT(keel::ArrayRef<Value>(natArgs, 2u));
    const Value mask = nkt::isnat(nats);
    EXPECT_EQ(mask.numel(), 2u);
    EXPECT_EQ(mask.logicalSpan().data()[0], 1u);
    EXPECT_EQ(mask.logicalSpan().data()[1], 1u);
}

TEST(TimeCppApiTest, NaTInvalidSizeThrowsAndLiteMultiOut)
{
    Value nanArg[1] = {Value::scalar(keel::kNaN)};
    EXPECT_THROW((void)nkt::NaT(keel::ArrayRef<Value>(nanArg, 1u)), numkit::Error);

    numkit::sys::LitePluginContext ctx;
    nkt::install(ctx);

    Value dvIn[1] = {Value::fromString("2026-03-15 14:20:10")};
    Value dvOuts[6];
    ctx.invoke("time", "datevec", keel::ArrayRef<Value>(dvIn, 1u), 6u, keel::MutArrayRef<Value>(dvOuts, 6u));
    EXPECT_DOUBLE_EQ(dvOuts[0].toScalar(), 2026.0);
    EXPECT_DOUBLE_EQ(dvOuts[1].toScalar(), 3.0);
    EXPECT_DOUBLE_EQ(dvOuts[2].toScalar(), 15.0);
    EXPECT_DOUBLE_EQ(dvOuts[3].toScalar(), 14.0);
    EXPECT_DOUBLE_EQ(dvOuts[4].toScalar(), 20.0);
    EXPECT_DOUBLE_EQ(dvOuts[5].toScalar(), 10.0);
}
