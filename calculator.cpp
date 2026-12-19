#include <iostream>
#include <vector>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <string>
#include <map>
#include <utility>
#include <limits>
#include <cctype>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <conio.h>
#include <io.h>
#if defined(_MSC_VER) && __has_include(<easyx.h>) && !defined(CALC_TERMINAL)
#define CALC_EASYX
#include <easyx.h>
#include <tchar.h>
#endif
#else
#include <termios.h>
#include <unistd.h>
#include <poll.h>
#endif
using namespace std;
vector<pair<double,double>> pts;

double lastAns = 0;
const double PI = 3.141592653589793;
const double E  = 2.718281828459045;
bool degMode = false;
bool hasError = false;
bool quiet = false;
double xmin = -10;
double xmax = 10;
const int N = 200;
string errMsg;
int errPos = -1;
string errLine;
struct HistoryEntry {
    string input, result;
};
vector<HistoryEntry> hist;

void setError(string msg, int p = -1)
{

    if (hasError) return;
    hasError = true;
    errMsg = msg;
    errPos = p;
    if (quiet) return;
    cout << "错误：" << msg;
    if (p >= 0) cout << "（第 " << p + 1 << " 列）";
    cout << endl;
    if (p >= 0)
    {
        cout << "  " << errLine << endl;
        cout << "  " << string(p, ' ') << "^" << endl;
    }
}

double toRad(double x)
{
    return degMode ? x * (PI / 180) : x;
}

double toDeg(double x)
{
    return degMode ? x * (180 / PI) : x;
}

double applyFunction(string name, double x, int namePos)
{
    if (name == "sin")   return sin(toRad(x));
    if (name == "cos")   return cos(toRad(x));
    if (name == "tan")
    {
        // 只拦截表示为奇数倍直角的参数，保留邻近的有限值。
        double period = degMode ? 180.0 : PI;
        if (abs(remainder(x, period)) == period / 2)
        { setError("tan 在奇数倍直角处无定义", namePos); return 0; }
        return tan(toRad(x));
    }
    if (name == "asin")
    {
        if (x < -1 || x > 1) { setError("asin 参数超出 [-1, 1]", namePos); return 0; }
        return toDeg(asin(x));
    }
    if (name == "acos")
    {
        if (x < -1 || x > 1) { setError("acos 参数超出 [-1, 1]", namePos); return 0; }
        return toDeg(acos(x));
    }
    if (name == "atan")  return toDeg(atan(x));
    if (name == "log")
    {
        if (x <= 0) { setError("log 参数必须大于 0", namePos); return 0; }
        return log10(x);
    }
    if (name == "ln")
    {
        if (x <= 0) { setError("ln 参数必须大于 0", namePos); return 0; }
        return log(x);
    }
    if (name == "exp")   return exp(x);
    if (name == "sqrt")
    {
        if (x < 0) { setError("sqrt 参数不能为负数", namePos); return 0; }
        return sqrt(x);
    }
    if (name == "abs")   return abs(x);
    if (name == "floor") return floor(x);
    if (name == "ceil")  return ceil(x);
    setError("未知函数 " + name, namePos);
    return 0;
}

bool isLetter(char c)
{ return (c >= 'a' && c <= 'z')
    || (c >= 'A' && c <= 'Z'); }
bool isNum(char c)
{ return (c >= '0' && c <= '9')
    || c == '.'; }
bool isReserved(string name)
{
    if (name == "pi" || name == "e" || name == "ans" || name == "root" ||
        name == "deg" || name == "rad" || name == "DEG" || name == "RAD" ||
        name == "history" || name == "help" || name == "exit") return true;
    string funcs[] = {"sin","cos","tan","asin","acos","atan",
                      "log","ln","exp","sqrt","abs","floor","ceil"};
    for (string f : funcs)
        if (f == name) return true;
    return false;
}
vector<string> tokens;
vector<int> tokenStart;
map<string, double> vars;
int pos = 0;
int expressionEnd = 0;
double parseExpr();
double parseTerm();
double parsePrimary();
double parsePower();
double parseUnary();
string s;

void addHistory(const string& input, const string& result)
{
    hist.push_back({input, result});
    if (hist.size() > 50) hist.erase(hist.begin());
}

bool interactive()
{
#ifdef _WIN32
    return _isatty(_fileno(stdin)) && _isatty(_fileno(stdout));
#else
    return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
#endif
}

// 离开输入或图像界面时自动还原终端。管道输入不改变终端状态。
class KeyMode {
#ifndef _WIN32
    termios original{};
#endif
public:
    bool ready = false;
    KeyMode()
    {
        if (!interactive()) return;
#ifdef _WIN32
        ready = true;
#else
        if (tcgetattr(STDIN_FILENO, &original) != 0) return;
        termios raw = original;
        raw.c_lflag &= ~(ICANON | ECHO | ISIG);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        ready = tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
#endif
    }
    ~KeyMode()
    {
#ifndef _WIN32
        if (ready) tcsetattr(STDIN_FILENO, TCSANOW, &original);
#endif
    }
};

enum Key { Up = 256, Down, Left, Right };
int readKey()
{
#ifdef _WIN32
    int c = _getch();
    if (c != 0 && c != 224) return c;
    switch (_getch()) {
        case 72: return Up;
        case 80: return Down;
        case 75: return Left;
        case 77: return Right;
    }
#else
    auto getByte = []() -> int {
        unsigned char b;
        return read(STDIN_FILENO, &b, 1) == 1 ? b : EOF;
    };
    int c = getByte();
    if (c != 27) return c;
    pollfd fd{STDIN_FILENO, POLLIN, 0};
    if (poll(&fd, 1, 100) <= 0) return 27;
    int prefix = getByte();
    if ((prefix != '[' && prefix != 'O') || poll(&fd, 1, 100) <= 0) return 27;
    switch (getByte()) {
        case 'A': return Up;
        case 'B': return Down;
        case 'C': return Right;
        case 'D': return Left;
    }
#endif
    return 0;
}

bool readLine(string& line)
{
    line.clear();
    KeyMode keys;
    if (!keys.ready) return bool(getline(cin, line));
    int idx = (int)hist.size();
    string draft;
    size_t cursor = 0;
    auto redraw = [&]() {
        cout << "\r\033[K> " << line;
        if (cursor < line.size()) cout << "\033[" << line.size() - cursor << 'D';
        cout << flush;
    };
    cout << "> " << flush;
    while (true)
    {
        int c = readKey();
        if (c == EOF || (c == 4 && line.empty())) { cout << endl; return false; }
        if (c == '\r' || c == '\n') { cout << endl; return true; }
        if (c == 3) { line.clear(); cout << "^C" << endl; return true; }
        if (c == Up && idx > 0)
        {
            if (idx == (int)hist.size()) draft = line;
            line = hist[--idx].input;
            cursor = line.size();
        }
        else if (c == Down && idx < (int)hist.size())
        {
            ++idx;
            line = idx == (int)hist.size() ? draft : hist[idx].input;
            cursor = line.size();
        }
        else if (c == Left && cursor > 0) --cursor;
        else if (c == Right && cursor < line.size()) ++cursor;
        else if ((c == 127 || c == 8) && cursor > 0) line.erase(--cursor, 1);
        else if (c >= 32 && c < 127)
        {
            bool append = cursor == line.size();
            line.insert(cursor++, 1, (char)c);
            if (append) { cout << (char)c << flush; continue; }
        }
        else continue;
        redraw();
    }
}

string formatNumber(double x)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "%.15g", x);
    string r = buf;
    if (r == "-0") r = "0";
    return r;
}

bool evalAtX(double x, double& y)
{
    auto it = vars.find("x");
    bool hadX = (it != vars.end());
    double oldX = hadX ? it->second : 0.0;
    bool oldQuiet = quiet;
    int oldPos = pos;

    vars["x"] = x;
    quiet = true;
    hasError = false;
    pos = 0;
    errMsg.clear();
    errPos = -1;
    y = parseExpr();
    if (!hasError && pos < (int)tokens.size()) setError("多余的输入", tokenStart[pos]);
    if (!hasError && !isfinite(y)) setError("结果超出范围", tokenStart[0]);
    bool ok = !hasError;

    if (hadX) vars["x"] = oldX;
    else vars.erase("x");
    quiet = oldQuiet;
    pos = oldPos;
    hasError = false;
    return ok;
}

bool derivAtX(double x, double& d)
{
    double h = 1e-6 * max(1.0, abs(x));
    double fp = 0, fm = 0, f0 = 0;
    bool okP = evalAtX(x + h, fp);
    bool okM = evalAtX(x - h, fm);
    if (okP && okM) { d = (fp - fm) / (2 * h); return isfinite(d); }
    if (okP && evalAtX(x, f0)) { d = (fp - f0) / h; return isfinite(d); }
    if (okM && evalAtX(x, f0)) { d = (f0 - fm) / h; return isfinite(d); }
    return false;
}

bool newton(double x0, double& root, string& msg, int& posOut)
{
    posOut = -1;
    double x = x0;
    for (int it = 0; it < 100; it++)
    {
        double fx = 0;
        if (!evalAtX(x, fx))
        {
            msg = errMsg.empty() ? "表达式无法求值" : errMsg;
            posOut = errPos;
            return false;
        }
        // 仅凭残差小会把系数很小的非零表达式误当作根。
        if (fx == 0) { root = x; return true; }
        double dfx = 0;
        if (!derivAtX(x, dfx)) { msg = "无法计算导数"; return false; }
        if (dfx == 0 || abs(dfx) < 1e-15 * abs(fx))
        { msg = "导数接近零，牛顿法无法继续"; return false; }
        double nx = x - fx / dfx;
        if (!isfinite(nx)) { msg = "迭代值超出范围"; return false; }
        if (abs(nx - x) <= 1e-12 * max(1.0, abs(nx)))
        {
            double fnx = 0;
            if (evalAtX(nx, fnx) && abs(fnx) <= 1e-11) { root = nx; return true; }
            msg = "迭代停滞，未能收敛";
            return false;
        }
        x = nx;
    }
    msg = "牛顿法在 100 次迭代内未收敛";
    return false;
}
// 终端和 EasyX 共用观察窗口与采样逻辑。
double ymin = -1, ymax = 1;
int verticalSteps = 0;
void samplePlot(int count)
{
    pts.clear();
    vector<double> ys;
    double step = (xmax - xmin) / count;
    for (int i = 0; i < count; ++i)
    {
        double x = xmin + i * step, y;
        if (evalAtX(x, y)) { pts.push_back({x, y}); ys.push_back(y); }
    }
    if (ys.empty()) return;
    sort(ys.begin(), ys.end());
    double low = ys[ys.size() * 2 / 100], high = ys[ys.size() * 98 / 100];
    // 常函数也要有非零的显示范围。先缩放端点，避免大数相减溢出。
    if (high == low)
    {
        double pad = max(1.0, abs(low) * 0.05);
        low = max(-numeric_limits<double>::max(), low - pad);
        high = min(numeric_limits<double>::max(), high + pad);
    }
    else
    {
        double pad = high * 0.04 - low * 0.04;
        low = max(-numeric_limits<double>::max(), low - pad);
        high = min(numeric_limits<double>::max(), high + pad);
    }
    double delta = verticalSteps * (high * 0.05 - low * 0.05);
    ymin = low + delta;
    ymax = high + delta;
    if (!isfinite(ymin) || !isfinite(ymax) || ymax <= ymin)
    { ymin = low; ymax = high; verticalSteps = 0; }
}

// 将坐标映射到 [0, last]。跨度溢出时先将三个数同比例缩小。
int project(double v, double lo, double hi, int last)
{
    if (!isfinite(hi - lo)) { lo /= 2; hi /= 2; v /= 2; }
    return (int)lround(clamp((v - lo) / (hi - lo), 0.0, 1.0) * last);
}

void drawPlot()
{
    const int W = 80, H = 30;
    if (pts.empty()) { cout << "当前窗口内没有可画的点" << endl; return; }
    vector<string> grid(H, string(W, ' '));
    int axisX = ymin <= 0 && ymax >= 0 ? project(0, ymin, ymax, H - 1) : -1;
    int axisY = xmin <= 0 && xmax >= 0 ? project(0, xmin, xmax, W - 1) : -1;
    for (int r = 0; r < H; ++r)
        for (int col = 0; col < W; ++col)
        {
            bool xAxis = H - 1 - r == axisX, yAxis = col == axisY;
            if ((xAxis && (yAxis || col % 10 == 0)) || (yAxis && r % 5 == 0))
                grid[r][col] = '+';
            else if (xAxis) grid[r][col] = '-';
            else if (yAxis) grid[r][col] = '|';
            else if (r % 5 == 0 || col % 10 == 0) grid[r][col] = '.';
        }
    for (auto [x,y] : pts)
    {
        if (y < ymin || y > ymax) continue;
        int col = project(x, xmin, xmax, W - 1);
        int row = H - 1 - project(y, ymin, ymax, H - 1);
        grid[row][col] = '*';
    }
    cout << "x: [" << xmin << ", " << xmax << "]  y: [" << ymin << ", " << ymax << "]" << endl;
    for (const auto& row : grid) cout << row << '\n';
    cout << flush;
}

bool movePlot(int key)
{
    double span = xmax - xmin, mid = xmin + span / 2;
    switch (key)
    {
        case Left:  mid -= span * 0.05; break;
        case Right: mid += span * 0.05; break;
        case Up:    if (verticalSteps < 1000) ++verticalSteps; return true;
        case Down:  if (verticalSteps > -1000) --verticalSteps; return true;
        case '+': case '=': span /= 1.2; break;
        case '-': span *= 1.2; break;
        case 'r': case 'R': xmin = -10; xmax = 10; verticalSteps = 0; return true;
        default: return false;
    }
    if (span < 1e-12 || span > 1e12 || mid - span / 2 >= mid + span / 2) return false;
    xmin = mid - span / 2;
    xmax = mid + span / 2;
    return true;
}

void plotKeys()
{
    KeyMode keys;
    if (!keys.ready) return;
    while (true)
    {
        cout << "[方向键平移  +/- 缩放  r 复位  q 退出]" << endl;
        int c = readKey();
        if (c == EOF || c == 3 || c == 4 || c == 27 || c == 'q' || c == 'Q' ||
            c == '\r' || c == '\n') break;
        if (movePlot(c))
        {
            samplePlot(N);
            cout << "\033[2J\033[H";
            drawPlot();
        }
    }
}

#ifdef CALC_EASYX
void plotWindow()
{
    const int L = 100, T = 50, W = 840, H = 480;
    initgraph(980, 610, EX_SHOWCONSOLE | EX_NOCLOSE);
    setbkcolor(RGB(248, 250, 252));
    setbkmode(TRANSPARENT);
    settextcolor(RGB(30, 55, 75));
    settextstyle(17, 0, _T("Consolas"));
    BeginBatchDraw();
    for (;;)
    {
        cleardevice();
        outtextxy(L, 15, _T("Arrows: pan    +/-: zoom    R: reset    Q / Esc: return"));
        if (pts.empty()) outtextxy(L, 240, _T("No points in view. Press R to reset."));
        else
        {
            int ax = T + H - project(0, ymin, ymax, H);
            int ay = L + project(0, xmin, xmax, W);
            TCHAR label[48];
            for (int i = 0; i <= 10; ++i)
            {
                int u = L + W * i / 10, v = T + H * i / 10;
                setlinecolor(RGB(210, 222, 232));
                line(u, T, u, T+H);
                line(L, v, L+W, v);
                setlinecolor(RGB(40, 60, 80));
                line(u, ax-3, u, ax+3);
                line(ay-3, v, ay+3, v);
                double f = i / 10.0;
                _stprintf_s(label, 48, _T("%.4g"), xmin*(1-f) + xmax*f);
                outtextxy(u-textwidth(label)/2, T+H+12, label);
                _stprintf_s(label, 48, _T("%.4g"), ymax*(1-f) + ymin*f);
                outtextxy(L-textwidth(label)-9, v-8, label);
            }
            if (ymin <= 0 && ymax >= 0) line(L, ax, L+W, ax);
            if (xmin <= 0 && xmax >= 0) line(ay, T, ay, T+H);
            outtextxy(L+W+15, ax-8, _T("x"));
            outtextxy(ay-4, T-19, _T("y"));
            setfillcolor(RGB(0, 117, 110));
            // 密集描点，避免跨越渐近线连线。
            for (auto [x,y] : pts)
                if (y >= ymin && y <= ymax)
                    solidcircle(L+project(x,xmin,xmax,W), T+H-project(y,ymin,ymax,H), 2);
        }
        FlushBatchDraw();
        ExMessage msg = getmessage(EX_KEY);
        if (msg.message != WM_KEYDOWN) continue;
        int key = msg.vkcode;
        if (key == VK_ESCAPE || key == VK_RETURN || key == 'Q') break;
        if (key == VK_LEFT) key = Left;
        else if (key == VK_RIGHT) key = Right;
        else if (key == VK_UP) key = Up;
        else if (key == VK_DOWN) key = Down;
        else if (key == VK_ADD || key == VK_OEM_PLUS) key = '+';
        else if (key == VK_SUBTRACT || key == VK_OEM_MINUS) key = '-';
        else if (key != 'R') continue;
        if (movePlot(key)) samplePlot(1680);
    }
    EndBatchDraw();
    closegraph();
}
#endif

// 按字符类别分组。空格只分隔词，不把 “1 2” 拼成 “12”。
bool tokenize()
{
    tokens.clear();
    tokenStart.clear();
    pos = 0;
    expressionEnd = (int)s.size();
    for (int i = 0; i < (int)s.size(); )
    {
        if (isspace((unsigned char)s[i])) { ++i; continue; }
        int start = i;
        char c = s[i++];
        if (isNum(c)) while (i < (int)s.size() && isNum(s[i])) ++i;
        else if (isLetter(c)) while (i < (int)s.size() && isLetter(s[i])) ++i;
        else if (string("+-*/^(),=").find(c) == string::npos)
        { setError("非法字符，请使用英文半角符号", start); return false; }
        if (tokens.size() >= 1024)
        { setError("算式过长，请分段计算", start); return false; }
        tokens.push_back(s.substr(start, i - start));
        tokenStart.push_back(start);
    }
    return !tokens.empty();
}

void calculate()
{
    const string& orig = s;
    hasError = false;
    errLine = s;
    replace(errLine.begin(), errLine.end(), '\t', ' ');
    errMsg.clear();
    errPos = -1;
    if (!tokenize()) return;
    if (tokens.size() == 1)
    {
        string cmd = tokens[0];
        if (cmd == "deg" || cmd == "DEG") { degMode = true; cout << "角度模式" << endl; return; }
        if (cmd == "rad" || cmd == "RAD") { degMode = false; cout << "弧度模式" << endl; return; }
        if (cmd == "history")
        {
            if (hist.empty()) cout << "暂无历史记录" << endl;
            for (const auto& entry : hist)
                cout << entry.input << "  =>  " << entry.result << endl;
            return;
        }
        if (cmd == "help")
        {
            cout << "计算  2^3^2   sin(pi/2)   a=3   ans+1   乘法请写 *\n"
                 << "函数  sin cos tan asin acos atan log ln exp sqrt abs floor ceil\n"
                 << "绘图  y=x^2-2   方向键平移，+/- 缩放，r 复位，q 返回\n"
                 << "求根  root(x^2-2,1)   参数为表达式和初值\n"
                 << "命令  deg / rad   history   exit   当前为"
                 << (degMode ? "角度模式" : "弧度模式") << endl;
            return;
        }
    }
    // 初值只求一次，逗号左侧的表达式要在每轮迭代中重新计算。
    if (tokens.size() >= 2 && tokens[0] == "root" && tokens[1] == "(")
    {
        int depth = 0;
        int comma = -1;
        int closeIdx = -1;
        bool bad = false;
        for (int i = 1; i < (int)tokens.size(); i++)
        {
            if (tokens[i] == "(") depth++;
            else if (tokens[i] == ")")
            {
                depth--;
                if (depth == 0) { closeIdx = i; break; }
            }
            else if (tokens[i] == "," && depth == 1)
            {
                if (comma != -1) { setError("多余的输入", tokenStart[i]); bad = true; break; }
                comma = i;
            }
        }
        if (bad) return;
        if (closeIdx == -1) { setError("缺少右括号", (int)s.size()); return; }
        if (closeIdx != (int)tokens.size() - 1)
        { setError("多余的输入", tokenStart[closeIdx + 1]); return; }
        if (comma == -1 || comma == 2 || comma == closeIdx - 1)
        { setError("root 需要两个参数:root(表达式, 初值)", tokenStart[0]); return; }

        vector<string> allTok = tokens;
        vector<int> allStart = tokenStart;
        tokens.assign(allTok.begin() + comma + 1, allTok.begin() + closeIdx);
        tokenStart.assign(allStart.begin() + comma + 1, allStart.begin() + closeIdx);
        pos = 0;
        hasError = false;
        expressionEnd = allStart[closeIdx];
        double x0 = parseExpr();
        if (hasError) return;
        if (pos != (int)tokens.size())
        {
            setError("多余的输入", pos < (int)tokenStart.size() ? tokenStart[pos] : expressionEnd);
            return;
        }
        if (!isfinite(x0))
        {
            setError("初值超出范围", -1);
            return;
        }
        tokens.assign(allTok.begin() + 2, allTok.begin() + comma);
        tokenStart.assign(allStart.begin() + 2, allStart.begin() + comma);
        pos = 0;
        expressionEnd = allStart[comma];
        double root = 0;
        string rmsg;
        int rpos = -1;
        if (!newton(x0, root, rmsg, rpos)) { setError(rmsg, rpos); return; }
        lastAns = root;
        cout << formatNumber(root) << endl;
        addHistory(orig, formatNumber(root));
        return;
    }
    if (tokens.size() >= 2 && tokens[0] == "y" && tokens[1] == "=")
    {
        tokens.erase(tokens.begin(), tokens.begin() + 2);
        tokenStart.erase(tokenStart.begin(), tokenStart.begin() + 2);
        movePlot('r');
        int count = N;
#ifdef CALC_EASYX
        if (interactive()) count = 1680;
#endif
        samplePlot(count);
        if (pts.empty())
        {
            setError(errMsg.empty() ? "当前范围内没有有效采样点" : errMsg, errPos);
            return;
        }
#ifdef CALC_EASYX
        if (interactive()) plotWindow();
        else
#endif
        {
            drawPlot();
            if (interactive()) plotKeys();
        }
        addHistory(orig, "函数图像");
        return;
    }

    bool assign = tokens.size() >= 2 && tokens[1] == "=";
    if (assign)
    {
        if (!isLetter(tokens[0][0]))
        { setError("赋值左边必须是变量名", tokenStart[0]); return; }
        if (isReserved(tokens[0]))
        { setError("不能给保留名称赋值 " + tokens[0], tokenStart[0]); return; }
        pos = 2;
    }

    // 完整解析成功才更新变量、ans 和历史记录。
    double value = parseExpr();
    if (hasError) return;
    if (pos != (int)tokens.size()) { setError("多余的输入", tokenStart[pos]); return; }
    if (!isfinite(value)) { setError("结果超出范围", (int)s.size()); return; }
    if (assign) vars[tokens[0]] = value;
    lastAns = value;
    string result = formatNumber(value);
    cout << result << endl;
    addHistory(orig, result);
}

int main()
{
#ifdef _WIN32
    const UINT oldCodePage = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    bool console = GetConsoleMode(output, &mode) != 0;
    if (console)
        SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#endif
    if (interactive()) cout << "科学计算器  |  help 查看用法，exit 退出" << endl;
    while (readLine(s))
    {
        if (!s.empty() && s.back() == '\r') s.pop_back();
        auto begin = s.find_first_not_of(" \t");
        if (begin == string::npos) continue;
        if (s.substr(begin, s.find_last_not_of(" \t") - begin + 1) == "exit")
            break;
        calculate();
    }
#ifdef _WIN32
    if (console) SetConsoleMode(output, mode);
    if (oldCodePage) SetConsoleOutputCP(oldCodePage);
#endif
    return 0;
}

// 括号内再次解析完整表达式，返回前消费配对的右括号。
double parseGroup()
{
    ++pos;
    double v = parseExpr();
    if (hasError) return 0;
    if (pos >= (int)tokens.size() || tokens[pos] != ")")
    {
        setError("缺少右括号", pos < (int)tokens.size() ? tokenStart[pos] : expressionEnd);
        return 0;
    }
    ++pos;
    return v;
}

double parsePrimary()
{
    if (pos >= (int)tokens.size())
    {
        setError("表达式不完整", expressionEnd);
        return 0;
    }
    if (tokens[pos] == "(") return parseGroup();
    if (isLetter(tokens[pos][0]))
    {
        string name = tokens[pos];
        int namePos = tokenStart[pos];
        ++pos;
        if (pos < (int)tokens.size() && tokens[pos] == "(")
        {
            double arg = parseGroup();
            if (hasError) return 0;
            double value = applyFunction(name, arg, namePos);
            if (!isfinite(value)) { setError("函数结果超出范围", namePos); return 0; }
            return value;
        }
        if (name == "pi") return PI;
        if (name == "e")  return E;
        if (name == "ans") return lastAns;
        if (vars.count(name)) return vars[name];
        setError("未知的名字 " + name, namePos);
        return 0;
    }
    if (tokens[pos] == ")")
    {
        setError("多余的右括号", tokenStart[pos]);
        return 0;
    }
    if (isNum(tokens[pos][0]))
    {
        int dots = 0;
        for (char ch : tokens[pos]) if (ch == '.') dots++;
        if (dots > 1 || tokens[pos] == ".") { setError("非法数字 " + tokens[pos], tokenStart[pos]); return 0; }
        double d = 0;
        try { d = stod(tokens[pos]); }
        catch (...) { setError("数字超出范围", tokenStart[pos]); return 0; }
        ++pos;
        return d;
    }
    setError("意外的符号 " + tokens[pos], tokenStart[pos]);
    return 0;
}

double parseTerm()
{
    double v = parseUnary();
    while (pos < (int)tokens.size() && (tokens[pos] == "*" || tokens[pos] == "/"))
    {
        int opPos = tokenStart[pos];
        string op = tokens[pos];
        ++pos;
        double r = parseUnary();
        if (hasError) return 0;
        if (op == "*") v = v * r;
        else
        {
            if (r == 0) { setError("除数为零", opPos); return 0; }
            v = v / r;
        }
        if (!isfinite(v)) { setError("结果超出范围", opPos); return 0; }
    }
    return v;
}

double parseExpr()
{
    double v = parseTerm();
    while (pos < (int)tokens.size() && (tokens[pos] == "+" || tokens[pos] == "-"))
    {
        int opPos = tokenStart[pos];
        string op = tokens[pos++];
        double r = parseTerm();
        if (hasError) return 0;
        if (op == "+") v = v + r;
        else           v = v - r;
        if (!isfinite(v)) { setError("结果超出范围", opPos); return 0; }
    }
    return v;
}

double parseUnary()
{
    if (pos < (int)tokens.size() && tokens[pos] == "-")
    {
        ++pos;
        return -parseUnary();
    }
    if (pos < (int)tokens.size() && tokens[pos] == "+")
    {
        ++pos;
        return parseUnary();
    }
    return parsePower();
}

double parsePower()
{
    double v = parsePrimary();
    if (hasError) return 0;
    if (pos < int(tokens.size()) && tokens[pos]== "^")
    {
        int opPos = tokenStart[pos++];
        double u = parseUnary();
        if (hasError) return 0;
        v = pow(v,u);
        if (!isfinite(v))
        { setError("乘方无实数结果或超出范围", opPos); return 0; }
    }
    return v;
}
