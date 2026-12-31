#include "FormulaEngine.hpp"
#include "check.hpp"
using namespace bos::sheets;

namespace {
struct Book {
    WorkbookStore wb;
    WorkbookCalculator::FormulaMap formulas;
    WorkbookCalculator calc;
    BriansDBDriver sql;

    void set(size_t sheet, const std::string& cell, const std::string& input) {
        const auto node = FormulaEngine::parse("=" + cell);
        const FormulaKey k{sheet, node->range.c0, node->range.r0};
        calc.forget(wb, k);
        formulas.erase(k.str());
        char* end = nullptr;
        const double v = std::strtod(input.c_str(), &end);
        if (input.starts_with("=")) formulas[k.str()] = input;
        else if (input.empty()) wb.sheet_at(sheet).store.clear_cell(k.col, k.row);
        else if (*end == '\0') wb.sheet_at(sheet).store.set_number(k.col, k.row, v);
        else wb.sheet_at(sheet).store.set_string(k.col, k.row, input);
    }
    std::string get(size_t sheet, const std::string& cell) {
        const auto node = FormulaEngine::parse("=" + cell);
        const auto v = wb.sheets()[sheet].store.get_cell(node->range.c0, node->range.r0);
        return FormulaValue::from_cell(v).to_text();
    }
    void run() { calc.recalculate(wb, formulas, &sql); }
    std::string eval(const std::string& f) {
        set(0, "Z99", f);
        run();
        const std::string out = get(0, "Z99");
        set(0, "Z99", "");
        return out;
    }
};

Book sample() {
    Book b;
    const char* names[] = {"Falcon", "Atlas", "falcon", "Vega", "Delta"};
    const char* states[] = {"Nominal", "Hold", "Nominal", "Nominal", "Hold"};
    const double values[] = {120, 85, 60, 200, 15};
    b.set(0, "A1", "Name"); b.set(0, "B1", "State"); b.set(0, "C1", "Value");
    for (int i = 0; i < 5; ++i) {
        const std::string r = std::to_string(i + 2);
        b.set(0, "A" + r, names[i]); b.set(0, "B" + r, states[i]); b.set(0, "C" + r, std::to_string(values[i]));
    }
    return b;
}
} // namespace

TEST(arithmetic_and_precedence) {
    Book b;
    CHECK_EQ(b.eval("=1+2*3"), "7");
    CHECK_EQ(b.eval("=(1+2)*3"), "9");
    CHECK_EQ(b.eval("=-2^2"), "4"); // As in Excel: the sign binds tighter than ^
    CHECK_EQ(b.eval("=2^3^2"), "64");
    CHECK_EQ(b.eval("=10-4-3"), "3");
    CHECK_EQ(b.eval("=50%*8"), "4");
    CHECK_EQ(b.eval("=\"a\"&1+1&\"b\""), "a2b");
    CHECK_EQ(b.eval("=0.1+0.2=0.3"), "TRUE");
    CHECK_EQ(b.eval("=\"ABC\"=\"abc\""), "TRUE");
    CHECK_EQ(b.eval("=1/0"), "#DIV/0!");
    CHECK_EQ(b.eval("=1+"), "#ERROR!");
    CHECK_EQ(b.eval("=NOSUCH(1)"), "#NAME?");
    CHECK_EQ(b.eval("=\"x\"*2"), "#VALUE!");
    CHECK_EQ(b.eval("=\"say \"\"hi\"\"\""), "say \"hi\"");
    CHECK_EQ(b.eval("=1e3+.5"), "1000.5");
}

TEST(nested_functions) {
    Book b = sample();
    CHECK_EQ(b.eval("=IF(AND(C2>100,OR(B2=\"Nominal\",NOT(C2=1))),\"Launch\",\"Hold\")"), "Launch");
    CHECK_EQ(b.eval("=ROUND(AVERAGE(C2:C6)/7,2)"), "13.71");
    CHECK_EQ(b.eval("=IFERROR(VLOOKUP(\"none\",A2:C6,3,FALSE),0)+MAX(C2:C6)"), "200");
    CHECK_EQ(b.eval("=LEN(CONCAT(A2:A6))"), "26");
    CHECK_EQ(b.eval("=SUM(C2:C6)-SUM(C2,C3)"), "275");
}

TEST(aggregates_ignore_blanks_and_text) {
    Book b;
    b.set(0, "A1", "10"); b.set(0, "A3", "20"); b.set(0, "A4", "text"); b.set(0, "A6", "30");
    CHECK_EQ(b.eval("=AVERAGE(A1:A6)"), "20");
    CHECK_EQ(b.eval("=COUNT(A1:A6)"), "3");
    CHECK_EQ(b.eval("=COUNTA(A1:A6)"), "4");
    CHECK_EQ(b.eval("=COUNTBLANK(A1:A6)"), "2");
    CHECK_EQ(b.eval("=MIN(A1:A6)&MAX(A1:A6)"), "1030");
    CHECK_EQ(b.eval("=SUM(A:A)"), "60");
    CHECK_EQ(b.eval("=STDEV(A1:A6)"), "10");
    CHECK_EQ(b.eval("=PRODUCT(A1:A3)"), "200");
    b.set(0, "A2", "=1/0");
    CHECK_EQ(b.eval("=SUM(A1:A6)"), "#DIV/0!");
    // A number that is replaced by text no longer counts
    b.set(0, "A2", ""); b.set(0, "A1", "gone");
    CHECK_EQ(b.eval("=SUM(A1:A6)"), "50");
}

TEST(lookups) {
    Book b = sample();
    CHECK_EQ(b.eval("=VLOOKUP(\"Vega\",A2:C6,3,FALSE)"), "200");
    CHECK_EQ(b.eval("=VLOOKUP(\"V*\",A2:C6,2,FALSE)"), "Nominal");
    CHECK_EQ(b.eval("=VLOOKUP(\"none\",A2:C6,3,FALSE)"), "#N/A");
    CHECK_EQ(b.eval("=VLOOKUP(\"Vega\",A2:C6,9,FALSE)"), "#REF!");
    CHECK_EQ(b.eval("=XLOOKUP(\"Atlas\",A2:A6,C2:C6)"), "85");
    CHECK_EQ(b.eval("=XLOOKUP(\"none\",A2:A6,C2:C6,\"?\")"), "?");
    CHECK_EQ(b.eval("=INDEX(C2:C6,MATCH(\"Delta\",A2:A6,0))"), "15");
    for (int i = 0; i < 4; ++i) { b.set(0, "E" + std::to_string(i + 1), std::to_string(i * 10)); b.set(0, "F" + std::to_string(i + 1), std::string(1, static_cast<char>('a' + i))); }
    CHECK_EQ(b.eval("=VLOOKUP(25,E1:F4,2)"), "c");
    CHECK_EQ(b.eval("=VLOOKUP(-1,E1:F4,2)"), "#N/A");
    CHECK_EQ(b.eval("=XLOOKUP(25,E1:E4,F1:F4,,1)"), "d");
    CHECK_EQ(b.eval("=CHOOSE(2,\"a\",\"b\")&SWITCH(3,1,\"x\",3,\"y\",\"z\")"), "by");
}

TEST(conditional_aggregates) {
    Book b = sample();
    CHECK_EQ(b.eval("=SUMIFS(C2:C6,A2:A6,\"Falcon\",B2:B6,\"Nominal\")"), "180");
    CHECK_EQ(b.eval("=COUNTIFS(C2:C6,\">=60\",C2:C6,\"<200\")"), "3");
    CHECK_EQ(b.eval("=AVERAGEIFS(C2:C6,B2:B6,\"Hold\")"), "50");
    CHECK_EQ(b.eval("=MAXIFS(C2:C6,B2:B6,\"<>Nominal\")&\"/\"&MINIFS(C2:C6,A2:A6,\"*a*\")"), "85/15");
    CHECK_EQ(b.eval("=SUMIF(A2:A6,\"?alcon\",C2:C6)"), "180");
    CHECK_EQ(b.eval("=COUNTIF(C2:C6,\">\"&C3)"), "2");
    CHECK_EQ(b.eval("=SUMPRODUCT((C2:C6>50)*(B2:B6=\"Nominal\")*C2:C6)"), "380");
}

TEST(math_functions) {
    Book b;
    const std::pair<const char*, const char*> cases[] = {
        {"=ROUND(2.675,2)", "2.68"}, {"=ROUND(-2.5,0)", "-3"}, {"=ROUND(1234,-2)", "1200"}, {"=ROUNDUP(3.01,1)", "3.1"}, {"=ROUNDDOWN(-3.19,1)", "-3.1"},
        {"=CEILING(7.2,0.5)", "7.5"}, {"=FLOOR(7.2,0.5)", "7"}, {"=MROUND(10,3)", "9"}, {"=MOD(-3,5)", "2"}, {"=QUOTIENT(-7,2)", "-3"}, {"=INT(-1.5)", "-2"}, {"=TRUNC(-1.59,1)", "-1.5"},
        {"=EVEN(3)&ODD(4)&EVEN(-1)", "45-2"}, {"=FACT(5)", "120"}, {"=COMBIN(10,3)", "120"}, {"=PERMUT(5,2)", "20"}, {"=GCD(24,36,60)", "12"}, {"=LCM(4,6)", "12"},
        {"=BITAND(12,10)&\",\"&BITOR(12,10)&\",\"&BITXOR(12,10)", "8,14,6"}, {"=BITLSHIFT(3,2)+BITRSHIFT(16,3)", "14"}, {"=LOG(8,2)", "3"}, {"=LOG10(1000)", "3"},
        {"=SQRT(-1)", "#NUM!"}, {"=LN(0)", "#NUM!"}, {"=ROUND(DEGREES(PI()),6)", "180"}, {"=ISODD(3)", "TRUE"}, {"=SIGN(-9)", "-1"}, {"=BASE(255,16,4)", "00FF"}, {"=DECIMAL(\"ff\",16)", "255"}};
    for (const auto& [f, want] : cases) CHECK_EQ(b.eval(f), std::string(want));
}

TEST(text_functions) {
    Book b;
    const std::pair<const char*, const char*> cases[] = {
        {"=LEFT(\"Falcon\",3)&RIGHT(\"Falcon\",2)&MID(\"Falcon\",3,2)", "Falonlc"}, {"=LEN(\"h\xC3\xA9llo\")", "5"}, {"=LEFT(\"\xC3\xA9t\xC3\xA9\",1)", "\xC3\xA9"},
        {"=TRIM(\"  a   b \")", "a b"}, {"=SUBSTITUTE(\"a-b-c\",\"-\",\"+\",2)", "a-b+c"}, {"=REPLACE(\"abcdef\",2,3,\"X\")", "aXef"}, {"=FIND(\"C\",\"abC\")", "3"}, {"=FIND(\"c\",\"abC\")", "#VALUE!"},
        {"=SEARCH(\"C\",\"abc\")", "3"}, {"=SEARCH(\"b?d\",\"abcd\")", "2"}, {"=PROPER(\"hello wORLD\")", "Hello World"}, {"=EXACT(\"a\",\"A\")", "FALSE"}, {"=REPT(\"ab\",3)", "ababab"},
        {"=ROMAN(1994)&ARABIC(\"MCMXCIV\")", "MCMXCIV1994"}, {"=TEXTJOIN(\", \",TRUE,\"a\",\"\",\"b\")", "a, b"}, {"=TEXT(1234.5,\"#,##0.00\")", "1,234.50"}, {"=TEXT(0.256,\"0.0%\")", "25.6%"},
        {"=TEXT(\"2026-03-09\",\"dd/mm/yyyy\")", "09/03/2026"}, {"=TEXT(DATE(2026,12,31),\"ddd d mmm yyyy\")", "Thu 31 Dec 2026"}, {"=VALUE(\"$1,234.50\")", "1234.5"}, {"=UPPER(\"a\")&LOWER(\"B\")", "Ab"}};
    for (const auto& [f, want] : cases) CHECK_EQ(b.eval(f), std::string(want));
}

TEST(dates) {
    Book b;
    CHECK_EQ(b.eval("=DATE(2026,14,1)"), "2027-02-01");
    CHECK_EQ(b.eval("=DATE(2026,1,31)+1"), "2026-02-01");
    CHECK_EQ(b.eval("=DATE(2026,3,1)-DATE(2026,2,1)"), "28");
    CHECK_EQ(b.eval("=EDATE(\"2024-01-31\",1)"), "2024-02-29");
    CHECK_EQ(b.eval("=EOMONTH(\"2026-02-10\",0)"), "2026-02-28");
    CHECK_EQ(b.eval("=DATEDIF(\"2024-02-29\",\"2026-02-28\",\"Y\")"), "1");
    CHECK_EQ(b.eval("=YEAR(\"2026-12-31\")&MONTH(\"12/31/2026\")&DAY(46387)"), "20261231");
    CHECK_EQ(b.eval("=WEEKDAY(\"2026-12-31\")"), "5");
    CHECK_EQ(b.eval("=DATEVALUE(\"1900-03-01\")"), "61");
    CHECK_EQ(b.eval("=\"2026-02-30\"+1"), "#VALUE!");
    CHECK(b.eval("=TODAY()").size() == 10);
}

TEST(statistics_and_finance) {
    Book b;
    const double x[] = {1, 2, 3, 4, 5}, y[] = {2.1, 3.9, 6.2, 7.8, 10.1};
    for (int i = 0; i < 5; ++i) { b.set(0, "A" + std::to_string(i + 1), std::to_string(x[i])); b.set(0, "B" + std::to_string(i + 1), std::to_string(y[i])); }
    CHECK_EQ(b.eval("=ROUND(SLOPE(B1:B5,A1:A5),4)"), "1.99");
    CHECK_EQ(b.eval("=ROUND(INTERCEPT(B1:B5,A1:A5),4)"), "0.05");
    CHECK_EQ(b.eval("=ROUND(RSQ(B1:B5,A1:A5),4)"), "0.9973");
    CHECK_EQ(b.eval("=MEDIAN(A1:A4)&\"/\"&PERCENTILE(A1:A5,0.9)&\"/\"&LARGE(A1:A5,2)&\"/\"&RANK(4,A1:A5)"), "2.5/4.6/4/2");
    CHECK_EQ(b.eval("=ROUND(PMT(0.05/12,360,200000),2)"), "-1073.64");
    CHECK_EQ(b.eval("=ROUND(FV(0.06/12,120,-200),2)"), "32775.87");
    CHECK_EQ(b.eval("=ROUND(PV(0.08/12,240,-500),2)"), "59777.15");
    CHECK_EQ(b.eval("=ROUND(NPER(0.01,-100,1000),4)"), "10.5886");
    CHECK_EQ(b.eval("=ROUND(RATE(48,-200,8000),6)"), "0.007701");
    b.set(0, "D1", "-70000"); b.set(0, "D2", "12000"); b.set(0, "D3", "15000"); b.set(0, "D4", "18000"); b.set(0, "D5", "21000"); b.set(0, "D6", "26000");
    CHECK_EQ(b.eval("=ROUND(IRR(D1:D6),4)"), "0.0866");
    CHECK_EQ(b.eval("=ROUND(NPV(0.1,D2:D6),2)"), "67316.69");
}

TEST(recalculation_follows_dependencies) {
    Book b;
    b.set(0, "A1", "1");
    b.set(0, "D1", "=C1+1"); b.set(0, "C1", "=IF(B1>5,B1,0)"); b.set(0, "B1", "=A1*2");
    b.run();
    CHECK_EQ(b.get(0, "D1"), "1");
    b.set(0, "A1", "10");
    b.run();
    CHECK_EQ(b.get(0, "D1"), "21");
    // A long chain must not exhaust the stack
    b.set(0, "F1", "1");
    for (int i = 2; i <= 20000; ++i) b.set(0, "F" + std::to_string(i), "=F" + std::to_string(i - 1) + "+1");
    b.run();
    CHECK_EQ(b.get(0, "F20000"), "20000");
}

TEST(deep_nesting_is_limited_not_fatal) {
    Book b;
    const auto nest = [](int n) { std::string f = "="; for (int i = 0; i < n; ++i) f += "ABS("; f += "1"; f.append(static_cast<size_t>(n), ')'); return f; };
    CHECK_EQ(b.eval(nest(60)), "1"); // Excel allows 64
    CHECK_EQ(b.eval(nest(100000)), "#ERROR!");
    CHECK_EQ(b.eval("=" + std::string(100000, '-') + "1"), "#ERROR!");
    const auto chain = [](int n) { std::string f = "=0"; for (int i = 0; i < n; ++i) f += "+1"; return f; };
    CHECK_EQ(b.eval(chain(900)), "900");
    CHECK_EQ(b.eval(chain(20000)), "#ERROR!");
    CHECK_EQ(b.eval("=1" + std::string(20000, '%')), "#ERROR!");
}

TEST(cycles_are_reported) {
    Book b;
    b.set(0, "A1", "=B1"); b.set(0, "B1", "=A1+1"); b.set(0, "C1", "=5"); b.set(0, "D1", "=SUM(D1:D3)");
    b.run();
    CHECK_EQ(b.get(0, "A1"), "#CYCLE!");
    CHECK_EQ(b.get(0, "D1"), "#CYCLE!");
    CHECK_EQ(b.get(0, "C1"), "5");
    b.set(0, "B1", "7");
    b.run();
    CHECK_EQ(b.get(0, "A1"), "7");
}

TEST(other_sheets) {
    Book b;
    (void)b.wb.add_sheet("My Data");
    b.set(1, "A1", "4"); b.set(1, "A2", "6");
    b.set(0, "A1", "=SUM('my data'!A1:A2)*2");
    b.set(1, "B1", "=Sheet1!A1+1");
    b.run();
    CHECK_EQ(b.get(0, "A1"), "20");
    CHECK_EQ(b.get(1, "B1"), "21");
    CHECK_EQ(b.eval("=Missing!A1"), "#REF!");
}

TEST(array_results_spill) {
    Book b;
    b.set(0, "A1", "1"); b.set(0, "A2", "2"); b.set(0, "A3", "3");
    b.set(0, "C1", "=A1:A3*10");
    b.set(0, "E1", "=SUM(C1:C3)");
    b.run();
    CHECK_EQ(b.get(0, "C3"), "30");
    CHECK_EQ(b.get(0, "E1"), "60");
    b.set(0, "C2", "x"); // In the way
    b.run();
    CHECK_EQ(b.get(0, "C1"), "#SPILL!");
    CHECK_EQ(b.get(0, "C3"), "");
    b.set(0, "C2", "");
    b.run();
    CHECK_EQ(b.get(0, "C2"), "20");
}

TEST(sql_queries) {
    Book b;
    b.sql.register_table("telemetry", {{"name", "status", "thrust"}, {{std::string("Falcon"), std::string("ok"), 90.0}, {std::string("Atlas"), std::string("hold"), 70.0}, {std::string("Vega"), std::string("ok"), 30.0}}});
    CHECK_EQ(b.eval("=SQL(\"SELECT COUNT(*) FROM telemetry\")"), "3");
    CHECK_EQ(b.eval("=SQL(\"SELECT SUM(thrust) AS total FROM telemetry WHERE status = 'ok' AND thrust > 50\")"), "90");
    CHECK_EQ(b.eval("=SQL(\"SELECT COUNT(*) FROM telemetry WHERE thrust < 40 OR status = 'hold'\")+1"), "3");
    b.set(0, "A1", "=SQL(\"SELECT name, thrust FROM telemetry ORDER BY thrust DESC LIMIT 2\")");
    b.run();
    CHECK_EQ(b.get(0, "A1") + b.get(0, "B1") + b.get(0, "A2") + b.get(0, "B2") + b.get(0, "A3") + b.get(0, "A4"), "namethrustFalcon90Atlas");
    CHECK_EQ(b.eval("=SQL(\"SELECT nope FROM telemetry\")"), "#VALUE!");
    const auto file = temp_file("t.bdb");
    CHECK(BriansDBDriver::write_binary_bdb_file(file, "t", {{"a", "b"}, {{1.0, std::string("x")}, {std::monostate{}, std::string("y")}}}));
    CHECK_EQ(b.eval("=SQL(\"SELECT COUNT(a) FROM t\",\"" + file.generic_string() + "\")"), "1");
}

TEST(references_shift_and_rename) {
    CHECK_EQ(FormulaEngine::shift_references("=A1+$B$2*SUM(C3:$D4)&\"A1\"", 1, 2), "=B3+$B$2*SUM(D5:$D6)&\"A1\"");
    CHECK_EQ(FormulaEngine::shift_references("=A1", 0, -1), "=#REF!");
    CHECK_EQ(FormulaEngine::shift_references("=LOG10(A1)+'A1 x'!B2+A:A", 1, 0), "=LOG10(B1)+'A1 x'!C2+B:B");
    CHECK_EQ(FormulaEngine::rename_sheet("=Data!A1+'Data'!B2&\"Data!\"+MyData!C3", "data", "New One"), "='New One'!A1+'New One'!B2&\"Data!\"+MyData!C3");
}
