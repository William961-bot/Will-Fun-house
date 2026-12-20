#include "challenges.hpp"

#include "html_preview.hpp"

#include <memory>
#include <regex>

namespace
{

// ------------------------------------------------------------ source helpers

// Replaces // and /* */ comments with spaces (string literals are left untouched).
std::string stripCode(const std::string& s)
{
    std::string out = s;
    size_t i = 0;
    while (i < s.size())
    {
        char c = s[i];
        if (c == '"' || c == '\'' || c == '`')
        {
            size_t j = i + 1;
            while (j < s.size() && s[j] != c && (c == '`' || s[j] != '\n')) j += (s[j] == '\\') ? 2 : 1;
            i = j + 1;
        }
        else if (c == '/' && i + 1 < s.size() && s[i + 1] == '/')
        {
            while (i < s.size() && s[i] != '\n') out[i++] = ' ';
        }
        else if (c == '/' && i + 1 < s.size() && s[i + 1] == '*')
        {
            size_t e = s.find("*/", i + 2);
            size_t stop = (e == std::string::npos) ? s.size() : e + 2;
            for (; i < stop; ++i)
                if (out[i] != '\n') out[i] = ' ';
        }
        else
            ++i;
    }
    return out;
}

std::string stripHtmlComments(const std::string& s)
{
    std::string out = s;
    size_t p = 0;
    while ((p = out.find("<!--", p)) != std::string::npos)
    {
        size_t e = out.find("-->", p + 4);
        size_t stop = (e == std::string::npos) ? out.size() : e + 3;
        for (size_t i = p; i < stop; ++i)
            if (out[i] != '\n') out[i] = ' ';
        p = stop;
    }
    return out;
}

// () {} [] balanced and every string closed - catches the classic "forgot a bracket/quote" bugs.
bool balanced(const std::string& s)
{
    std::vector<char> st;
    size_t i = 0;
    while (i < s.size())
    {
        char c = s[i];
        if (c == '"' || c == '\'' || c == '`')
        {
            size_t j = i + 1;
            while (j < s.size() && s[j] != c)
            {
                if (c != '`' && s[j] == '\n') return false;
                j += (s[j] == '\\') ? 2 : 1;
            }
            if (j >= s.size()) return false;
            i = j + 1;
            continue;
        }
        if (c == '(' || c == '{' || c == '[')
            st.push_back(c);
        else if (c == ')' || c == '}' || c == ']')
        {
            char open = c == ')' ? '(' : (c == '}' ? '{' : '[');
            if (st.empty() || st.back() != open) return false;
            st.pop_back();
        }
        ++i;
    }
    return st.empty();
}

int countMatches(const std::shared_ptr<std::regex>& re, const std::string& s)
{
    int n = 0;
    for (auto it = std::sregex_iterator(s.begin(), s.end(), *re); it != std::sregex_iterator(); ++it) ++n;
    return n;
}

std::shared_ptr<std::regex> makeRe(const std::string& pat, bool icase)
{
    auto flags = std::regex::ECMAScript;
    if (icase) flags |= std::regex::icase;
    return std::make_shared<std::regex>(pat, flags);
}

// ------------------------------------------------------------ check builders

Check has(std::string label, const std::string& pat, int minCount = 1, bool icase = false)
{
    auto re = makeRe(pat, icase);
    return {std::move(label), [re, minCount](const std::string& s) { return countMatches(re, s) >= minCount; }};
}

Check hasAny(std::string label, const std::vector<std::string>& pats)
{
    std::vector<std::shared_ptr<std::regex>> res;
    for (auto& p : pats) res.push_back(makeRe(p, false));
    return {std::move(label), [res](const std::string& s)
            {
                for (auto& r : res)
                    if (std::regex_search(s, *r)) return true;
                return false;
            }};
}

Check lacks(std::string label, const std::string& pat)
{
    auto re = makeRe(pat, false);
    return {std::move(label), [re](const std::string& s) { return !std::regex_search(s, *re); }};
}

Check balancedCheck()
{
    return {"Brackets ( ) { } [ ] and quotes are balanced", [](const std::string& s) { return balanced(s); }};
}

Check htmlOk()
{
    return {"Every tag is opened and closed correctly", [](const std::string& s) { return html::errorsOf(s).empty(); }};
}

// Regex applied to the inner text of the first <tag>...</tag>.
Check within(std::string label, const std::string& tag, const std::string& pat, int minCount = 1)
{
    auto outer = makeRe("<" + tag + "\\b[^>]*>([\\s\\S]*?)</" + tag + "\\s*>", true);
    auto inner = makeRe(pat, true);
    return {std::move(label), [outer, inner, minCount](const std::string& s)
            {
                std::smatch m;
                if (!std::regex_search(s, m, *outer)) return false;
                std::string body = m[1].str();
                return countMatches(inner, body) >= minCount;
            }};
}


Check coutReachable()
{
    return hasAny("cout is reachable (std::cout or using namespace std)", {"\\bstd\\s*::\\s*cout\\b", "using\\s+namespace\\s+std\\s*;"});
}

// ------------------------------------------------------------ curriculum

std::vector<Challenge> makeCpp()
{
    std::vector<Challenge> v;

    {
        Challenge c;
        c.title = "Power Cell";
        c.topic = "Variables & types";
        c.mode = "LEARN";
        c.lang = Lang::Cpp;
        c.xp = 40;
        c.brief = R"X(The generator lost all of its variables. A VARIABLE is a named box that stores a value.
In C++ you write the type, then the name, then = and a value:
    int health = 100;
'int' holds whole numbers. Every statement ends with a semicolon ;
MISSION: Declare an int named power and set it to 100 to send current into the generator.)X";
        c.starter = "// Restore the generator's power level.\n@@\n";
        c.reference = "int power = 100;";
        c.compare = "Java:  int power = 100;\nJavaScript:  let power = 100;\nHTML has no variables - it describes content:  <p id=\"power\">100</p>";
        c.success = "Current surges through the coils. Cell 1 of the generator lights up!";
        c.hints = {"Start with the type of data. Whole numbers use the keyword: int",
                   "The pattern is:  type name = value;   ->   int ___ = ___;",
                   "Type exactly:  int power = 100;"};
        c.checks = {has("Declares an int named power", "\\bint\\s+power\\b"),
                    has("Sets power to 100", "\\bint\\s+power\\s*=\\s*100\\b"),
                    has("Statement ends with a semicolon", "\\bint\\s+power\\s*=\\s*100\\s*;")};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Speak to the Core";
        c.topic = "Output with cout";
        c.mode = "LEARN";
        c.lang = Lang::Cpp;
        c.xp = 40;
        c.brief = R"X(Programs talk through OUTPUT. In C++, std::cout sends text to the screen using <<
    std::cout << "Hello";
Text goes inside double quotes. cout lives in the <iostream> header, and every C++ program starts running at main().
MISSION: Print POWER ONLINE so the generator's display wakes up.)X";
        c.starter = "#include <iostream>\n\nint main()\n{\n    // print POWER ONLINE here\n    @@\n    return 0;\n}\n";
        c.reference = "#include <iostream>\n\nint main()\n{\n    std::cout << \"POWER ONLINE\" << std::endl;\n    return 0;\n}\n";
        c.compare = "Java:  System.out.println(\"POWER ONLINE\");\nJavaScript:  console.log(\"POWER ONLINE\");\nHTML:  <p>POWER ONLINE</p>  (shows text on a page)";
        c.success = "The generator display flickers: POWER ONLINE. Cell 2 charges!";
        c.hints = {"You need the stream std::cout followed by the << operator.",
                   "Pattern:  std::cout << \"some text\";",
                   "Type:  std::cout << \"POWER ONLINE\";   (inside main, before return)"};
        c.checks = {has("Includes the <iostream> header", "#\\s*include\\s*<iostream>"),
                    has("Has an int main() function", "\\bint\\s+main\\s*\\("),
                    coutReachable(),
                    has("Prints exactly POWER ONLINE with cout", "\\bcout\\s*<<\\s*\"POWER ONLINE\"\\s*(<<\\s*(std\\s*::\\s*)?endl\\s*|<<\\s*\"\\\\n\"\\s*)?;"),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Fuel Gate";
        c.topic = "Conditions & operators";
        c.mode = "PRACTICE";
        c.lang = Lang::Cpp;
        c.xp = 60;
        c.brief = R"X(Programs make decisions with if / else. Conditions use comparison operators:
    <   >   <=   >=   ==   !=       (== compares, = assigns!)
    if (x < 10) { ... } else { ... }
MISSION: The fuel gauge reads 40. If fuel is below 50 print LOW FUEL, otherwise print FUEL OK.)X";
        c.starter = "#include <iostream>\n\nint main()\n{\n    int fuel = 40;\n\n    @@\n\n    return 0;\n}\n";
        c.reference = "#include <iostream>\n\nint main()\n{\n    int fuel = 40;\n\n    if (fuel < 50)\n    {\n        std::cout << \"LOW FUEL\";\n    }\n    else\n    {\n        std::cout << \"FUEL OK\";\n    }\n\n    return 0;\n}\n";
        c.compare = "Java:  if (fuel < 50) { ... } else { ... }\nJavaScript:  if (fuel < 50) { ... } else { ... }   (use === to compare)\nAll three share the same C-style if/else shape.";
        c.success = "The fuel gate clunks open and diesel floods the turbine. Cell 3 lights up!";
        c.hints = {"Use an if statement whose condition compares fuel with 50.",
                   "if (fuel < 50) { print LOW FUEL } else { print FUEL OK }",
                   "if (fuel < 50) { std::cout << \"LOW FUEL\"; } else { std::cout << \"FUEL OK\"; }"};
        c.checks = {has("Uses if (fuel < 50)", "\\bif\\s*\\(\\s*fuel\\s*<\\s*50\\s*\\)"),
                    has("Has an else branch", "\\belse\\b"),
                    has("Prints LOW FUEL", "\"LOW FUEL\""),
                    has("Prints FUEL OK", "\"FUEL OK\""),
                    coutReachable(),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Stuck Turbine";
        c.topic = "Loops + reading errors";
        c.mode = "DEBUG";
        c.lang = Lang::Cpp;
        c.xp = 70;
        c.brief = R"X(A LOOP repeats code. A for loop has three parts: start; condition; step.
    for (int i = 0; i < 3; i++) { ... }
This turbine program has 3 bugs and will not compile. Read it the way a compiler would!
MISSION: Fix the code so it prints "spin 0" through "spin 4" - the loop must run 5 times (i = 0..4).)X";
        c.starter = "#include <iostream>\n\nint main()\n{\n    for (int i = 0; i < 5; i++\n    {\n        std::cout << \"spin \" << i << std::endl\n    }\n    retrun 0;\n}\n";
        c.reference = "#include <iostream>\n\nint main()\n{\n    for (int i = 0; i < 5; i++)\n    {\n        std::cout << \"spin \" << i << std::endl;\n    }\n    return 0;\n}\n";
        c.compare = "Java:  for (int i = 0; i < 5; i++) { System.out.println(\"spin \" + i); }\nJavaScript:  for (let i = 0; i < 5; i++) { console.log(\"spin \" + i); }";
        c.success = "The turbine shudders, then spins up to full speed. Cell 4 lights up!";
        c.hints = {"Three bugs: one missing ), one missing ;, one misspelled keyword.",
                   "The for(...) header needs a closing ) and cout's line needs a ; at the end. Check the last keyword too.",
                   "for (int i = 0; i < 5; i++)  /  std::cout << \"spin \" << i << std::endl;  /  return 0;"};
        c.checks = {has("for loop header is complete and runs i = 0..4",
                        "\\bfor\\s*\\(\\s*int\\s+i\\s*=\\s*0\\s*;\\s*i\\s*<\\s*5\\s*;\\s*(i\\s*\\+\\+|\\+\\+\\s*i|i\\s*\\+=\\s*1)\\s*\\)"),
                    has("cout line prints \"spin \" and i, ending with ;",
                        "\\bcout\\s*<<\\s*\"spin\\s*\"\\s*<<\\s*i\\s*(<<\\s*(std\\s*::\\s*)?endl\\s*)?;"),
                    lacks("'return' is spelled correctly", "\\bretrun\\b"),
                    has("Returns 0 from main", "\\breturn\\s+0\\s*;"),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Charge Converter";
        c.topic = "Functions";
        c.mode = "BUILD";
        c.lang = Lang::Cpp;
        c.xp = 100;
        c.live = false;
        c.brief = R"X(REQUIREMENTS - no template this time. Design it yourself:
 * A function named chargeCell that takes one int and returns an int.
 * It returns the given value multiplied by 2.
 * In main(), call chargeCell(21) and store the answer in an int named result.
 * Print result with std::cout.
A function looks like:  return_type name(parameters) { ...  return value; })X";
        c.starter = "// Build the converter yourself.\n@@\n";
        c.reference = "#include <iostream>\n\nint chargeCell(int level)\n{\n    return level * 2;\n}\n\nint main()\n{\n    int result = chargeCell(21);\n    std::cout << result << std::endl;\n    return 0;\n}\n";
        c.compare = "Java:  static int chargeCell(int level) { return level * 2; }\nJavaScript:  function chargeCell(level) { return level * 2; }";
        c.success = "The converter hums: 21 in, 42 out. All five cells blaze - GENERATOR FULLY RESTORED!";
        c.hints = {"You need two functions: chargeCell and main. Define chargeCell above main.",
                   "int chargeCell(int level) { return ...; }   then call it in main and save the value.",
                   "int chargeCell(int level) { return level * 2; }   int result = chargeCell(21);   std::cout << result;"};
        c.checks = {has("Includes <iostream>", "#\\s*include\\s*<iostream>"),
                    has("Function chargeCell(int) returns int and doubles its input",
                        "\\bint\\s+chargeCell\\s*\\(\\s*int\\s+(\\w+)\\s*\\)\\s*\\{[^}]*\\breturn\\s+(\\1\\s*\\*\\s*2|2\\s*\\*\\s*\\1|\\1\\s*\\+\\s*\\1)\\s*;"),
                    has("main() stores chargeCell(21) in int result", "\\bint\\s+result\\s*=\\s*chargeCell\\s*\\(\\s*21\\s*\\)\\s*;"),
                    has("Prints result with cout", "\\bcout\\s*<<\\s*result\\b"),
                    coutReachable(),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    return v;
}

std::vector<Challenge> makeJava()
{
    std::vector<Challenge> v;

    {
        Challenge c;
        c.title = "Robot Identity";
        c.topic = "Variables & types";
        c.mode = "LEARN";
        c.lang = Lang::Java;
        c.xp = 40;
        c.brief = R"X(Java is strongly typed: every variable declares its type first.
    int battery = 100;          (whole number)
    String name = "Guard";      (text - capital S, double quotes!)
(Real programs put these inside a class - you'll do that in the next mission.)
MISSION: Give the security robot an identity: a String called name holding "SENTRY" and an int called battery holding 100.)X";
        c.starter = "// Robot configuration\n@@\n";
        c.reference = "String name = \"SENTRY\";\nint battery = 100;";
        c.compare = "C++:  std::string name = \"SENTRY\"; int battery = 100;\nJavaScript:  let name = \"SENTRY\"; let battery = 100;";
        c.success = "The robot's chassis twitches as its identity loads. Repair 1 of 5 complete!";
        c.hints = {"You need two variables: one String, one int.",
                   "String name = \"...\";   and   int battery = ...;",
                   "String name = \"SENTRY\";\nint battery = 100;"};
        c.checks = {has("String name holds \"SENTRY\"", "\\bString\\s+name\\s*=\\s*\"SENTRY\"\\s*;"),
                    has("int battery holds 100", "\\bint\\s+battery\\s*=\\s*100\\s*;")};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "First Boot";
        c.topic = "Classes, main & output";
        c.mode = "LEARN";
        c.lang = Lang::Java;
        c.xp = 40;
        c.brief = R"X(Every Java program lives inside a CLASS, and starts at main:
    public class Robot {
        public static void main(String[] args) {
            System.out.println("Hi");
        }
    }
println prints a line of text.
MISSION: Make the robot print ROBOT ONLINE.)X";
        c.starter = "public class Robot {\n    public static void main(String[] args) {\n        // print ROBOT ONLINE\n        @@\n    }\n}\n";
        c.reference = "public class Robot {\n    public static void main(String[] args) {\n        System.out.println(\"ROBOT ONLINE\");\n    }\n}\n";
        c.compare = "C++:  std::cout << \"ROBOT ONLINE\";\nJavaScript:  console.log(\"ROBOT ONLINE\");\nJava needs the class + main wrapper; JavaScript and C++ (main only) need less.";
        c.success = "Optical sensors ignite - the robot's eyes glow. Repair 2 of 5 complete!";
        c.hints = {"Use System.out.println(...) with the text in double quotes.",
                   "System.out.println(\"some text\");",
                   "System.out.println(\"ROBOT ONLINE\");"};
        c.checks = {has("Class is named Robot", "\\bclass\\s+Robot\\b"),
                    has("Has public static void main(String[] args)", "public\\s+static\\s+void\\s+main\\s*\\(\\s*String\\s*(\\[\\s*\\]\\s*\\w+|\\w+\\s*\\[\\s*\\]|\\.\\.\\.\\s*\\w+)\\s*\\)"),
                    has("Prints ROBOT ONLINE with System.out.println", "System\\s*\\.\\s*out\\s*\\.\\s*println\\s*\\(\\s*\"ROBOT ONLINE\"\\s*\\)\\s*;"),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Patrol Route";
        c.topic = "Loops & string joining";
        c.mode = "PRACTICE";
        c.lang = Lang::Java;
        c.xp = 60;
        c.brief = R"X(Loops in Java look just like C++. Join text and numbers with +
    for (int i = 0; i < 3; i++) {
        System.out.println("Step " + i);
    }
MISSION: Inside main, make the robot patrol 3 times: use a for loop that prints "PATROL " followed by the counter.)X";
        c.starter = "public class Robot {\n    public static void main(String[] args) {\n        @@\n    }\n}\n";
        c.reference = "public class Robot {\n    public static void main(String[] args) {\n        for (int i = 0; i < 3; i++) {\n            System.out.println(\"PATROL \" + i);\n        }\n    }\n}\n";
        c.compare = "C++:  for (int i = 0; i < 3; i++) { std::cout << \"PATROL \" << i; }\nJavaScript:  for (let i = 0; i < 3; i++) { console.log(\"PATROL \" + i); }";
        c.success = "Servos whir - the robot's arms swing into patrol stance. Repair 3 of 5 complete!";
        c.hints = {"A for loop with i starting at 0 and stopping before 3.",
                   "for (int i = 0; i < 3; i++) { System.out.println(\"PATROL \" + i); }",
                   "Put that for loop between the braces of main."};
        c.checks = {has("Loop runs 3 times: for (int i = 0; i < 3; i++)", "\\bfor\\s*\\(\\s*int\\s+(\\w+)\\s*=\\s*0\\s*;\\s*\\1\\s*<\\s*3\\s*;\\s*(\\1\\s*\\+\\+|\\+\\+\\s*\\1|\\1\\s*\\+=\\s*1)\\s*\\)"),
                    has("Prints \"PATROL \" joined with the counter", "System\\s*\\.\\s*out\\s*\\.\\s*println\\s*\\(\\s*\"PATROL\\s*\"\\s*\\+\\s*\\w+\\s*\\)\\s*;"),
                    has("Code is inside class Robot's main", "\\bclass\\s+Robot\\b[\\s\\S]*\\bmain\\s*\\("),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Glitched Sensor";
        c.topic = "Types + syntax errors";
        c.mode = "DEBUG";
        c.lang = Lang::Java;
        c.xp = 70;
        c.brief = R"X(Java is picky: type names are case-sensitive, text needs DOUBLE quotes, and statements end with ;
The sensor program below has 3 bugs. Compiler errors are clues - hunt them down!
MISSION: Fix the sensor so it declares label = "SENSOR-7", reading = 42, and prints ALERT: SENSOR-7 when reading is above 40.)X";
        c.starter = "public class Sensor {\n    public static void main(String[] args) {\n        string label = 'SENSOR-7';\n        int reading = 42\n        if (reading > 40) {\n            System.out.println(\"ALERT: \" + label);\n        }\n    }\n}\n";
        c.reference = "public class Sensor {\n    public static void main(String[] args) {\n        String label = \"SENSOR-7\";\n        int reading = 42;\n        if (reading > 40) {\n            System.out.println(\"ALERT: \" + label);\n        }\n    }\n}\n";
        c.compare = "C++ has std::string (lowercase) while Java's String is a capital-S class.\nJavaScript accepts single OR double quotes; Java only accepts double quotes for text.";
        c.success = "Static clears from the robot's sensors. The shield emitter powers up. Repair 4 of 5 complete!";
        c.hints = {"Bugs: the type name's capitalization, the quote style, and one missing semicolon.",
                   "It's String (capital S), text uses \"double quotes\", and every statement ends with ;",
                   "String label = \"SENSOR-7\";   int reading = 42;"};
        c.checks = {has("label is a String holding \"SENSOR-7\"", "\\bString\\s+label\\s*=\\s*\"SENSOR-7\"\\s*;"),
                    has("reading is an int set to 42;", "\\bint\\s+reading\\s*=\\s*42\\s*;"),
                    lacks("No lowercase 'string' type", "\\bstring\\b"),
                    has("Still checks if (reading > 40)", "\\bif\\s*\\(\\s*reading\\s*>\\s*40\\s*\\)"),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Battery Class";
        c.topic = "Classes, constructors, methods";
        c.mode = "BUILD";
        c.lang = Lang::Java;
        c.xp = 100;
        c.live = false;
        c.brief = R"X(REQUIREMENTS - design the robot's power system as a class:
 * A class named Robot with a private int field named battery.
 * A constructor Robot(int battery) that stores the value in the field.
 * A public method void charge() that adds 10 to battery.
 * A public method int getBattery() that returns battery.
Objects come from classes:   Robot r = new Robot(50);   r.charge();)X";
        c.starter = "// Build the Robot class yourself.\n@@\n";
        c.reference = "public class Robot {\n    private int battery;\n\n    public Robot(int battery) {\n        this.battery = battery;\n    }\n\n    public void charge() {\n        battery += 10;\n    }\n\n    public int getBattery() {\n        return battery;\n    }\n}\n";
        c.compare = "C++:  class Robot { int battery; public: Robot(int b) : battery(b) {} void charge() { battery += 10; } };\nJavaScript:  class Robot { constructor(b) { this.battery = b; } charge() { this.battery += 10; } }";
        c.success = "The Robot class compiles and boots: SENTRY IS FULLY ONLINE and patrolling the bay!";
        c.hints = {"Start with public class Robot { ... } and put everything inside the braces.",
                   "Field: private int battery;  Constructor has the class name and no return type.",
                   "public Robot(int battery) { this.battery = battery; }   public void charge() { battery += 10; }   public int getBattery() { return battery; }"};
        c.checks = {has("Class Robot exists", "\\bclass\\s+Robot\\b"),
                    has("Private int field named battery", "\\bprivate\\s+int\\s+battery\\s*;"),
                    has("Constructor Robot(int ...) stores its argument in battery", "\\bRobot\\s*\\(\\s*int\\s+(\\w+)\\s*\\)\\s*\\{[^}]*\\bbattery\\s*=\\s*\\1\\s*;"),
                    has("void charge() adds 10 to battery", "\\bvoid\\s+charge\\s*\\(\\s*\\)\\s*\\{[^}]*\\bbattery\\s*(\\+=\\s*10|=\\s*(this\\s*\\.\\s*)?battery\\s*\\+\\s*10)\\s*;"),
                    has("int getBattery() returns battery", "\\bint\\s+getBattery\\s*\\(\\s*\\)\\s*\\{[^}]*\\breturn\\s+(this\\s*\\.\\s*)?battery\\s*;"),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    return v;
}

std::vector<Challenge> makeJs()
{
    std::vector<Challenge> v;

    {
        Challenge c;
        c.title = "Voltage";
        c.topic = "let & const";
        c.mode = "LEARN";
        c.lang = Lang::Js;
        c.xp = 40;
        c.brief = R"X(JavaScript declares variables with let (can change later) or const (fixed forever).
    let score = 0;
    const NAME = "Player";
JavaScript works out the type by itself - numbers, text, true/false and more.
MISSION: Create a let variable voltage holding 220, and a const variable panelName holding "MAIN".)X";
        c.starter = "// Wire up the control panel.\n@@\n";
        c.reference = "let voltage = 220;\nconst panelName = \"MAIN\";";
        c.compare = "C++:  int voltage = 220;\nJava:  int voltage = 220;\nJavaScript has no type keyword: let/const are enough.";
        c.success = "Indicator LEDs blink awake - the panel has power. Switch 1 of 5 online!";
        c.hints = {"One line with let, one line with const.",
                   "let name = value;    const name = value;   (text goes in quotes)",
                   "let voltage = 220;\nconst panelName = \"MAIN\";"};
        c.checks = {has("let voltage = 220", "\\blet\\s+voltage\\s*=\\s*220\\b"),
                    has("const panelName = \"MAIN\"", "\\bconst\\s+panelName\\s*=\\s*([\"'])MAIN\\1")};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Activate Switch";
        c.topic = "Functions";
        c.mode = "LEARN";
        c.lang = Lang::Js;
        c.xp = 40;
        c.brief = R"X(A FUNCTION is a reusable block of code. Define it once, call it whenever you like:
    function greet(name) { console.log("Hi " + name); }
    greet("Ada");
console.log() prints to the browser's console.
MISSION: Write a function named activate that logs PANEL ACTIVE, then call activate().)X";
        c.starter = "// define activate() then call it\n@@\n";
        c.reference = "function activate() {\n    console.log(\"PANEL ACTIVE\");\n}\n\nactivate();";
        c.compare = "C++:  void activate() { std::cout << \"PANEL ACTIVE\"; }\nJava:  static void activate() { System.out.println(\"PANEL ACTIVE\"); }";
        c.success = "Relays click one by one. The panel's status screen lights up. Switch 2 of 5 online!";
        c.hints = {"Start with the word function, then the name, then () and { }.",
                   "function activate() { console.log(\"...\"); }    activate();",
                   "Defining a function does not run it - remember the call: activate();"};
        {
            auto def = makeRe("\\bfunction\\s+activate\\s*\\(\\s*\\)|\\b(const|let|var)\\s+activate\\s*=\\s*(\\(\\s*\\)\\s*=>|function\\s*\\(\\s*\\))", false);
            auto call = makeRe("\\bactivate\\s*\\(\\s*\\)", false);
            auto decl = makeRe("\\bfunction\\s+activate\\s*\\(", false);
            c.checks = {Check{"Defines a function named activate", [def](const std::string& s) { return std::regex_search(s, *def); }},
                        has("It logs PANEL ACTIVE with console.log", "console\\s*\\.\\s*log\\s*\\(\\s*([\"'])PANEL ACTIVE\\1\\s*\\)"),
                        Check{"activate() is actually called", [call, decl](const std::string& s)
                              { return countMatches(call, s) >= (std::regex_search(s, *decl) ? 2 : 1); }},
                        balancedCheck()};
        }
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Switch Bank";
        c.topic = "Arrays & loops";
        c.mode = "PRACTICE";
        c.lang = Lang::Js;
        c.xp = 60;
        c.brief = R"X(An ARRAY is an ordered list:   const colors = ["red", "green"];
colors[0] is "red" and colors.length is 2. Visit every item with a loop:
    for (const c of colors) { console.log(c); }
    colors.forEach(c => console.log(c));
MISSION: Make an array named switches holding "A", "B", "C", "D" (in that order), then log every switch with a loop.)X";
        c.starter = "@@\n";
        c.reference = "const switches = [\"A\", \"B\", \"C\", \"D\"];\n\nfor (const s of switches) {\n    console.log(s);\n}";
        c.compare = "C++:  std::vector<std::string> switches = {\"A\",\"B\",\"C\",\"D\"};\nJava:  String[] switches = {\"A\",\"B\",\"C\",\"D\"};";
        c.success = "Four toggle switches slam into place along the panel. Switch 3 of 5 online!";
        c.hints = {"Array literals use [ ] with commas between the items.",
                   "const switches = [\"A\", \"B\", \"C\", \"D\"];   then for (const s of switches) { ... }",
                   "for (const s of switches) { console.log(s); }"};
        c.checks = {has("Array switches = [\"A\",\"B\",\"C\",\"D\"]", "\\b(const|let|var)\\s+switches\\s*=\\s*\\[\\s*([\"'])A\\2\\s*,\\s*([\"'])B\\3\\s*,\\s*([\"'])C\\4\\s*,\\s*([\"'])D\\5\\s*\\]"),
                    hasAny("Loops over switches (for...of, forEach or for)",
                           {"\\bfor\\s*\\(\\s*(const|let|var)\\s+\\w+\\s+of\\s+switches\\s*\\)", "\\bswitches\\s*\\.\\s*forEach\\s*\\(",
                            "\\bfor\\s*\\(\\s*(let|var)\\s+\\w+\\s*=\\s*0\\s*;[^;]*switches\\s*\\.\\s*length"}),
                    has("Logs with console.log", "console\\s*\\.\\s*log\\s*\\("),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Bad Wiring";
        c.topic = "Conditions & = vs ===";
        c.mode = "DEBUG";
        c.lang = Lang::Js;
        c.xp = 70;
        c.brief = R"X(In JavaScript = ASSIGNS a value, while === COMPARES two values. Mixing them up is a classic bug!
Also: keywords are case-sensitive (let, not Let) and every ( needs its ).
MISSION: Fix the code so checkLoad logs OVERLOAD when the value is above 80, and STABLE otherwise. Then it should still be called with load.)X";
        c.starter = "Let load = 75;\n\nfunction checkLoad(value) {\n  if (value = 80) {\n    console.log(\"OVERLOAD\";\n  } else {\n    console.log(\"STABLE\");\n  }\n}\n\ncheckLoad(load);\n";
        c.reference = "let load = 75;\n\nfunction checkLoad(value) {\n  if (value > 80) {\n    console.log(\"OVERLOAD\");\n  } else {\n    console.log(\"STABLE\");\n  }\n}\n\ncheckLoad(load);\n";
        c.compare = "C++/Java also use == for comparing and = for assigning.\nJavaScript adds === (strict equality) - prefer it over ==.";
        c.success = "Sparks stop flying - the wiring holds. The panel's power meter climbs. Switch 4 of 5 online!";
        c.hints = {"Bugs: 'Let' capitalization, the condition, and a missing parenthesis.",
                   "The condition should compare with an operator like >, not assign with a single =.",
                   "let load = 75;    if (value > 80) {    console.log(\"OVERLOAD\");"};
        c.checks = {lacks("'let' is spelled in lower case", "\\bLet\\b"),
                    has("Condition checks value above 80 (if (value > 80))", "\\bif\\s*\\(\\s*value\\s*(>\\s*80|>=\\s*81)\\s*\\)"),
                    has("Logs OVERLOAD correctly", "console\\s*\\.\\s*log\\s*\\(\\s*([\"'])OVERLOAD\\1\\s*\\)"),
                    has("Logs STABLE for the else case", "console\\s*\\.\\s*log\\s*\\(\\s*([\"'])STABLE\\1\\s*\\)"),
                    has("checkLoad(load) is still called", "\\bcheckLoad\\s*\\(\\s*load\\s*\\)"),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Power Button";
        c.topic = "DOM & events (HTML + JS)";
        c.mode = "BUILD";
        c.lang = Lang::Js;
        c.xp = 100;
        c.live = false;
        c.brief = R"X(HTML = what EXISTS on the page.  JavaScript = what the page can DO.
The control-panel page already contains this HTML element:
    <button id="powerButton">Restore Power</button>
REQUIREMENTS:  * Find the button with document.getElementById  * Store it in a const named button
 * Add a "click" event listener to it  * The listener must call restorePower()  (restorePower already exists)
Events look like:  element.addEventListener("click", function() { ... });)X";
        c.starter = "// restorePower() is already defined for you.\n@@\n";
        c.reference = "const button = document.getElementById(\"powerButton\");\n\nbutton.addEventListener(\"click\", function() {\n    restorePower();\n});";
        c.compare = "HTML:  <button id=\"powerButton\">   (the thing)\nJavaScript:  getElementById(\"powerButton\")  (finds the thing) + addEventListener  (gives it behavior)";
        c.success = "You click the button: the whole panel roars to life. CONTROL PANEL FULLY RESTORED!";
        c.hints = {"First grab the element by its id, then attach the listener to that element.",
                   "const button = document.getElementById(\"powerButton\");   button.addEventListener(\"click\", ...);",
                   "button.addEventListener(\"click\", function() { restorePower(); });"};
        c.checks = {has("const button = document.getElementById(\"powerButton\")", "\\bconst\\s+button\\s*=\\s*document\\s*\\.\\s*getElementById\\s*\\(\\s*([\"'])powerButton\\1\\s*\\)"),
                    has("Adds a \"click\" event listener to button", "\\bbutton\\s*\\.\\s*addEventListener\\s*\\(\\s*([\"'])click\\1"),
                    has("The listener calls restorePower()", "\\brestorePower\\s*\\(\\s*\\)"),
                    balancedCheck()};
        v.push_back(std::move(c));
    }
    return v;
}

std::vector<Challenge> makeHtml()
{
    std::vector<Challenge> v;

    {
        Challenge c;
        c.title = "Blank Page";
        c.topic = "Document structure";
        c.mode = "LEARN";
        c.lang = Lang::Html;
        c.xp = 40;
        c.brief = R"X(Every web page shares the same skeleton. Tags come in pairs: <body> ... </body>
    <!DOCTYPE html>  says "this is modern HTML".     <html> wraps the whole page.
    <head> holds info ABOUT the page (like <title>).  <body> holds what people SEE.
MISSION: Rebuild the skeleton: doctype, html, head with a title, then body. Watch the preview's tab title change!)X";
        c.starter = "<!-- rebuild the page skeleton -->\n@@\n";
        c.reference = "<!DOCTYPE html>\n<html>\n<head>\n  <title>System</title>\n</head>\n<body>\n</body>\n</html>\n";
        c.compare = "HTML is MARKUP, not a programming language: it describes structure and content and has no variables or loops.";
        c.success = "The dead monitor wall flickers: a blank browser window appears. Panel 1 of 5 rebuilt!";
        c.hints = {"Start with <!DOCTYPE html>, then wrap everything in <html> ... </html>.",
                   "Inside html: <head><title>...</title></head> then <body></body>.",
                   "<!DOCTYPE html><html><head><title>System</title></head><body></body></html>"};
        c.checks = {has("Starts with <!DOCTYPE html>", "<!DOCTYPE\\s+html\\s*>", 1, true),
                    has("Has <html> ... </html>", "<html[^>]*>[\\s\\S]*</html\\s*>", 1, true),
                    has("Has a <title> with text inside <head>", "<head[^>]*>[\\s\\S]*<title>\\s*[^<\\s][^<]*</title>[\\s\\S]*</head\\s*>", 1, true),
                    has("Has <body> ... </body> after the head", "</head\\s*>\\s*<body[^>]*>[\\s\\S]*</body\\s*>", 1, true),
                    htmlOk()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Headline";
        c.topic = "Headings & paragraphs";
        c.mode = "LEARN";
        c.lang = Lang::Html;
        c.xp = 40;
        c.brief = R"X(Headings give a page its outline: <h1> is the biggest and most important, <h6> the smallest.
    <h1>Title</h1>      <h2>Subtitle</h2>      <p>A paragraph of text.</p>
Use one <h1> per page. Text goes BETWEEN the opening and closing tag.
MISSION: In the body add an <h1> reading SYSTEM ONLINE, an <h2> reading Status, and a <p> with any sentence.)X";
        c.starter = "<!DOCTYPE html>\n<html>\n<head>\n  <title>System</title>\n</head>\n<body>\n  @@\n</body>\n</html>\n";
        c.reference = "<!DOCTYPE html>\n<html>\n<head>\n  <title>System</title>\n</head>\n<body>\n  <h1>SYSTEM ONLINE</h1>\n  <h2>Status</h2>\n  <p>All systems are running.</p>\n</body>\n</html>\n";
        c.compare = "The same idea in JavaScript later:  document.querySelector(\"h1\").textContent = \"SYSTEM ONLINE\";";
        c.success = "A bright headline burns across the monitor wall: SYSTEM ONLINE. Panel 2 of 5 rebuilt!";
        c.hints = {"Use <h1>...</h1>, <h2>...</h2> and <p>...</p> inside <body>.",
                   "<h1>SYSTEM ONLINE</h1> then <h2>Status</h2> then <p>your text</p>",
                   "Don't forget the closing tags that start with </"};
        c.checks = {has("<h1> contains SYSTEM ONLINE", "<h1[^>]*>\\s*SYSTEM ONLINE\\s*</h1\\s*>", 1, true),
                    has("<h2> contains Status", "<h2[^>]*>\\s*Status\\s*</h2\\s*>", 1, true),
                    has("A <p> paragraph with some text", "<p[^>]*>\\s*[^<\\s][^<]*</p\\s*>", 1, true),
                    within("Content sits inside <body>", "body", "<h1", 1),
                    htmlOk()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Links & Lists";
        c.topic = "Links, images, lists";
        c.mode = "PRACTICE";
        c.lang = Lang::Html;
        c.xp = 60;
        c.brief = R"X(    <a href="page.html">Click me</a>     link (href = where it goes)
    <img src="logo.png" alt="Company logo">    image (no closing tag; alt describes it for screen readers)
    <ul> <li>Item</li> <li>Item</li> </ul>     bullet list   (<ol> = numbered list)
MISSION: In the body add a <ul> with at least 3 <li> items, one <a> link with an href, and one <img> with both src and alt.)X";
        c.starter = "<!DOCTYPE html>\n<html>\n<head>\n  <title>Systems</title>\n</head>\n<body>\n  @@\n</body>\n</html>\n";
        c.reference = "<!DOCTYPE html>\n<html>\n<head>\n  <title>Systems</title>\n</head>\n<body>\n  <ul>\n    <li>Power</li>\n    <li>Network</li>\n    <li>Display</li>\n  </ul>\n  <a href=\"status.html\">View status</a>\n  <img src=\"logo.png\" alt=\"System logo\">\n</body>\n</html>\n";
        c.compare = "Later, JavaScript can react to a link:  link.addEventListener(\"click\", ...)  - HTML says what exists, JS says what it does.";
        c.success = "The monitor grows a menu, a link and a picture frame. Panel 3 of 5 rebuilt!";
        c.hints = {"A list is <ul> wrapping several <li> items.",
                   "<a href=\"status.html\">text</a>   <img src=\"logo.png\" alt=\"description\">",
                   "Give the list 3 items: <li>Power</li><li>Network</li><li>Display</li>"};
        c.checks = {has("A <ul> list", "<ul[^>]*>", 1, true),
                    has("At least 3 <li> items", "<li[^>]*>\\s*[^<\\s][^<]*(</li\\s*>|<)", 3, true),
                    has("A link: <a href=\"...\">text</a>", "<a\\s[^>]*href\\s*=\\s*[\"'][^\"']+[\"'][^>]*>\\s*[^<\\s][^<]*</a\\s*>", 1, true),
                    has("An <img> with src and alt text", "<img\\b(?=[^>]*\\bsrc\\s*=)(?=[^>]*\\balt\\s*=\\s*[\"'][^\"']+[\"'])[^>]*>", 1, true),
                    htmlOk()};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Corrupted Interface";
        c.topic = "Valid, accessible markup";
        c.mode = "DEBUG";
        c.lang = Lang::Html;
        c.xp = 70;
        c.brief = R"X(Browsers forgive messy HTML, but broken markup causes strange pages. Look at the parser notes below the preview!
Common bugs: tags never closed, tags closed in the wrong order (<h1>...</h2>), unquoted attribute values, images with no alt text.
MISSION: Repair the corrupted control interface. Close every tag, match the headings, quote the href value, and give the image alt text.)X";
        c.starter = "<!DOCTYPE html>\n<html>\n<head>\n  <title>Control Interface\n</head>\n<body>\n  <h1>Control Interface</h2>\n  <p>Systems status:\n  <ul>\n    <li>Power\n    <li>Network</li>\n  <a href=status.html>View status</a>\n  <img src=\"logo.png\">\n  <button>Reboot\n</body>\n</html>\n";
        c.reference = "<!DOCTYPE html>\n<html>\n<head>\n  <title>Control Interface</title>\n</head>\n<body>\n  <h1>Control Interface</h1>\n  <p>Systems status:</p>\n  <ul>\n    <li>Power</li>\n    <li>Network</li>\n  </ul>\n  <a href=\"status.html\">View status</a>\n  <img src=\"logo.png\" alt=\"System logo\">\n  <button>Reboot</button>\n</body>\n</html>\n";
        c.compare = "Accessible HTML matters: alt text lets screen readers describe images, and correct nesting keeps the page predictable.";
        c.success = "Garbled glyphs snap into clean layout. The interface is no longer corrupted. Panel 4 of 5 rebuilt!";
        c.hints = {"Read each error in the parser notes: they tell you which tag and which line.",
                   "Close <title>, use </h1> to match <h1>, close <ul>, quote the href, add alt=\"...\" to the img, close <button>.",
                   "<title>..</title>  <h1>..</h1>  </ul>  href=\"status.html\"  alt=\"System logo\"  <button>Reboot</button>"};
        c.checks = {htmlOk(),
                    has("<h1> is closed with </h1>", "<h1[^>]*>[^<]*</h1\\s*>", 1, true),
                    has("href value is in quotes", "<a\\s[^>]*href\\s*=\\s*[\"'][^\"']+[\"']", 1, true),
                    has("The <img> has alt text", "<img\\b[^>]*\\balt\\s*=\\s*[\"'][^\"']+[\"']", 1, true),
                    has("<button> has a label and a closing tag", "<button[^>]*>\\s*[^<\\s][^<]*</button\\s*>", 1, true)};
        v.push_back(std::move(c));
    }
    {
        Challenge c;
        c.title = "Interface Blueprint";
        c.topic = "Semantic page structure";
        c.mode = "BUILD";
        c.lang = Lang::Html;
        c.xp = 100;
        c.live = false;
        c.brief = R"X(REQUIREMENTS - rebuild the whole control-room interface using SEMANTIC tags (they describe the role of each part):
 * A valid page skeleton (doctype, html, head with title, body).
 * <header> holding an <h1> and a <nav> with at least 2 links.
 * <main> holding a <section> that has an <h2> and a <p>, plus <button id="powerButton">Restore Power</button>.
 * <footer> holding a <p>.   Semantic tags get a labelled outline in the preview.)X";
        c.starter = "@@\n";
        c.reference = "<!DOCTYPE html>\n<html>\n<head>\n  <title>Control Room</title>\n</head>\n<body>\n  <header>\n    <h1>Control Room</h1>\n    <nav>\n      <a href=\"home.html\">Home</a>\n      <a href=\"status.html\">Status</a>\n    </nav>\n  </header>\n  <main>\n    <section>\n      <h2>Main Power</h2>\n      <p>Press the button to restore power.</p>\n    </section>\n    <button id=\"powerButton\">Restore Power</button>\n  </main>\n  <footer>\n    <p>Boot Sector Systems</p>\n  </footer>\n</body>\n</html>\n";
        c.compare = "HTML builds the button. The JavaScript track's last mission (Power Button) makes THIS button do something:\nHTML = structure.  JavaScript = behavior.  (A future CSS track adds appearance.)";
        c.success = "The full interface renders, header to footer. HTML WEB TERMINAL FULLY RESTORED!";
        c.hints = {"Sketch the outline first: header, main (with section), footer - all inside body.",
                   "<header><h1>..</h1><nav><a href=\"..\">..</a><a href=\"..\">..</a></nav></header>",
                   "<main><section><h2>..</h2><p>..</p></section><button id=\"powerButton\">Restore Power</button></main>  <footer><p>..</p></footer>"};
        c.checks = {has("Valid skeleton: doctype, html, head + title, body",
                        "<!DOCTYPE\\s+html\\s*>[\\s\\S]*<html[^>]*>[\\s\\S]*<head[^>]*>[\\s\\S]*<title>[^<]+</title>[\\s\\S]*</head\\s*>[\\s\\S]*<body[^>]*>[\\s\\S]*</body\\s*>[\\s\\S]*</html\\s*>", 1, true),
                    within("<header> has an <h1>", "header", "<h1[^>]*>[^<]+</h1", 1),
                    within("<header> has a <nav> with 2+ links", "header", "<nav[^>]*>[\\s\\S]*(<a\\s[^>]*href[^>]*>[^<]+</a\\s*>[\\s\\S]*){2}</nav\\s*>", 1),
                    within("<main> has a <section> with <h2> and <p>", "main", "<section[^>]*>(?=[\\s\\S]*<h2[^>]*>[^<]+</h2)(?=[\\s\\S]*<p[^>]*>[^<]+</p)[\\s\\S]*</section\\s*>", 1),
                    within("<main> has button id=\"powerButton\"", "main", "<button[^>]*\\bid\\s*=\\s*[\"']powerButton[\"'][^>]*>[^<]+</button\\s*>", 1),
                    within("<footer> has a <p>", "footer", "<p[^>]*>[^<]+</p", 1),
                    htmlOk()};
        v.push_back(std::move(c));
    }
    return v;
}

} // namespace

std::vector<bool> Challenge::evaluate(const std::string& code) const
{
    std::string src = (lang == Lang::Html) ? stripHtmlComments(code) : stripCode(code);
    std::vector<bool> out;
    out.reserve(checks.size());
    for (auto& c : checks) out.push_back(c.test(src));
    return out;
}

const std::vector<Challenge>& challenges(Track t)
{
    static const std::vector<Challenge> all[TRACK_COUNT] = {makeCpp(), makeJava(), makeJs(), makeHtml()};
    return all[t];
}
