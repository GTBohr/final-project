#include <iostream>
#include <vector>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <string>
#include <map>
#include <termios.h>
#include <unistd.h>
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
long long N = 200;
string errMsg;
int errPos = -1;
string errLine;
vector<string> hist;
void setError(string msg, int p = -1)
{
    if (quiet) { hasError = true; errMsg = msg; errPos = p; return; }
    if (hasError) return;
    hasError = true;
    errMsg = msg;
    errPos = p;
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
    if(degMode){return x*PI/180;}
    else{return x;}
}
double toDeg(double x)
{
    if(degMode){return x*180/PI;}
    else{return x;}
}
double applyFunction(string name, double x, int namePos)
{
    if (name == "sin")   return sin(toRad(x));
    if (name == "cos")   return cos(toRad(x));
    if (name == "tan")   return tan(toRad(x));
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
    if (name == "pi" || name == "e") return true;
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
double parseExpr();
double parseTerm();
double parsePrimary();
double parsePower();
double parseUnary();
string s;

void addHistory(const string& line)
{
    hist.push_back(line);
    if (hist.size() > 50) hist.erase(hist.begin());
}

bool readLine(string& line)
{
    line.clear();
    if (!isatty(STDIN_FILENO))
        return (bool)getline(cin, line);

    termios orig;
    tcgetattr(STDIN_FILENO, &orig);
    termios raw = orig;
    raw.c_lflag &= ~(ICANON | ECHO | ISIG);   
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);

    int idx = (int)hist.size();   
    string draft;                
    const string prompt = "> ";

    auto restore = [&]() { tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig); };
    auto redraw = [&]() { cout << "\r\033[K" << prompt << line << flush; };

    cout << prompt << flush;
    while (true)
    {
        int c = getchar();
        if (c == EOF) { restore(); cout << endl; return false; }
        if (c == '\r' || c == '\n') { restore(); cout << endl; return true; }
        if (c == 3) { line.clear(); restore(); cout << "^C" << endl; return true; }  
        if (c == 4) { if (line.empty()) { restore(); cout << endl; return false; } continue; }
        if (c == 127 || c == 8)
        {
            if (!line.empty()) { line.pop_back(); cout << "\b \b" << flush; }
            continue;
        }
        if (c == 27)                                 
        {
            int a = getchar();
            int b = getchar();
            if (a != '[') continue;
            if (b == 'A' && idx > 0)
            {
                if (idx == (int)hist.size()) draft = line;
                idx--;
                line = hist[idx];
                redraw();
            }
            else if (b == 'B' && idx < (int)hist.size())
            {
                idx++;
                line = (idx == (int)hist.size()) ? draft : hist[idx];
                redraw();
            }
            continue;
        }
        if (c >= 32 && c < 127) { line += (char)c; cout << (char)c << flush; }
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
    y = parseExpr();
    bool ok = !hasError && pos == (int)tokens.size() && isfinite(y);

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
        if (abs(fx) <= 1e-11) { root = x; return true; }
        double dfx = 0;
        if (!derivAtX(x, dfx)) { msg = "无法计算导数"; return false; }
        if (abs(dfx) <= 1e-8 * max(1.0, abs(fx)))
        { msg = "导数接近零，牛顿法无法继续"; return false; }
        double nx = x - fx / dfx;
        if (!isfinite(nx)) { msg = "迭代值超出范围"; return false; }
        if (abs(nx - x) <= 1e-12 * max(1.0, abs(nx)))
        {
            double fnx = 0;
            if (evalAtX(nx, fnx) && abs(fnx) <= 1e-8) { root = nx; return true; }
            msg = "迭代停滞，未能收敛";
            return false;
        }
        x = nx;
    }
    msg = "牛顿法在 100 次迭代内未收敛";
    return false;
}
void samplePlot()
{
    pts.clear();
    double step = (xmax - xmin) / N;
    for (int i = 0; i < N; i++)
    {
        double x = xmin + i * step;
        double y = 0;
        if (evalAtX(x, y)) pts.push_back({x, y});
    }
}

void drawPlot()
{
    const int W = 80, H = 30;
    if (pts.empty())
    {
        cout << "当前窗口内没有可画的点" << endl;
        return;
    }
    vector<double> ys;
    for (auto& p : pts) ys.push_back(p.second);
    sort(ys.begin(), ys.end());
    double ymin = ys[ys.size() * 2 / 100];
    double ymax = ys[ys.size() * 98 / 100];
    if (!(ymax > ymin)) { ymin -= 1; ymax += 1; }

    vector<string> g(H, string(W, ' '));

    bool hasXAxis = (0 >= ymin && 0 <= ymax);
    bool hasYAxis = (0 >= (double)xmin && 0 <= (double)xmax);
    if (hasXAxis)
    {
        int r0 = (int)((ymax - 0) / (ymax - ymin) * (H - 1) + 0.5);
        for (int c = 0; c < W; c++) g[r0][c] = '-';
    }
    if (hasYAxis)
    {
        int c0 = (int)((0 - (double)xmin) / ((double)xmax - (double)xmin) * (W - 1) + 0.5);
        for (int r = 0; r < H; r++) g[r][c0] = '|';
    }
    if (hasXAxis && hasYAxis)
    {
        int r0 = (int)((ymax - 0) / (ymax - ymin) * (H - 1) + 0.5);
        int c0 = (int)((0 - (double)xmin) / ((double)xmax - (double)xmin) * (W - 1) + 0.5);
        g[r0][c0] = '+';
    }


    for (auto& p : pts)
    {
        double x = p.first, y = p.second;
        if (y < ymin || y > ymax) continue;
        int c = (int)((x - (double)xmin) / ((double)xmax - (double)xmin) * (W - 1) + 0.5);
        int r = (int)((ymax - y) / (ymax - ymin) * (H - 1) + 0.5);
        if (c < 0) c = 0;
        if (c >= W) c = W - 1;
        if (r < 0) r = 0;
        if (r >= H) r = H - 1;
        g[r][c] = '*';
    }

    cout << "x: [" << xmin << ", " << xmax << "]  y: [" << ymin << ", " << ymax << "]" << endl;
    for (int r = 0; r < H; r++) cout << g[r] << endl;
}
void plotKeys()
{
    termios orig;
    tcgetattr(STDIN_FILENO, &orig);
    termios raw = orig;
    raw.c_lflag &= ~(ICANON | ECHO | ISIG);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);

    while (true)
    {
        int c = getchar();
        if (c == EOF || c == 3 || c == 'q' || c == 'Q' || c == '\r' || c == '\n') break;
        double span = xmax - xmin;
        bool changed = false;
        if (c == '+')
        {
            double mid = (xmin + xmax) / 2;
            xmin = mid - span / 2 / 1.2;
            xmax = mid + span / 2 / 1.2;
            changed = true;
        }
        else if (c == '-')
        {
            double mid = (xmin + xmax) / 2;
            xmin = mid - span / 2 * 1.2;
            xmax = mid + span / 2 * 1.2;
            changed = true;
        }
        else if (c == 27)
        {
            int a = getchar();
            int b = getchar();
            if (a == '[' && b == 'D') { xmin -= span * 0.05; xmax -= span * 0.05; changed = true; }
            else if (a == '[' && b == 'C') { xmin += span * 0.05; xmax += span * 0.05; changed = true; }
        }
        if (changed)
        {
            samplePlot();
            cout << "\033[2J\033[H" << flush;   
            drawPlot();
            cout << "[←/→ 平移  +/- 缩放  q 退出]" << endl;
        }
    }
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig);
    cout << endl;
}

int main()
{
    while(readLine(s))
    {
    string orig = s;
    s.erase(remove(s.begin(), s.end(), ' '), s.end());
    tokens.clear();
    tokenStart.clear();
    pos = 0;
    hasError = false;
    errLine = s;
    if (s.empty()){continue;}
    else
    {
    if (s == "deg")
    { degMode = true;  cout << "角度模式" << endl; continue; }
    if (s == "rad")
    { degMode = false; cout << "弧度模式" << endl; continue; }
    string cur = "";
    int curStart = 0;
    for (int i = 0; i < (int)s.size(); i++)
    {
        char c = s[i];
        if (isNum(c) || isLetter(c))
        {
            if (cur.empty()){ cur += c; curStart = i;}
            else{
                if (isNum(cur[0]) == isLetter(c))
                {
                    tokens.push_back(cur);
                    tokenStart.push_back(curStart);
                    cur = "";
                    curStart = i;
                    cur += c;}
                else{
                    cur += c;
                }
                }
        }
        else
        {
            if (cur.size()!= 0){tokens.push_back(cur); tokenStart.push_back(curStart); cur = "";}
            if (string("+-*/^(),=").find(c) == string::npos)
            {
                setError(string("非法字符 ") + c, i);
                break;
            }
            string m = "";
            m += c;
            tokens.push_back(m);
            tokenStart.push_back(i);
        }
    }
    if (cur.size() != 0){tokens.push_back(cur); tokenStart.push_back(curStart);}
    }
    if (hasError) continue;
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
        if (bad) continue;
        if (closeIdx == -1) { setError("缺少右括号", (int)s.size()); continue; }
        if (closeIdx != (int)tokens.size() - 1)
        { setError("多余的输入", tokenStart[closeIdx + 1]); continue; }
        if (comma == -1 || comma == 2 || comma == closeIdx - 1)
        { setError("root 需要两个参数:root(表达式, 初值)", tokenStart[0]); continue; }

        vector<string> allTok = tokens;
        vector<int> allStart = tokenStart;
        tokens.assign(allTok.begin() + comma + 1, allTok.begin() + closeIdx);
        tokenStart.assign(allStart.begin() + comma + 1, allStart.begin() + closeIdx);
        pos = 0;
        hasError = false;
        double x0 = parseExpr();
        if (hasError) continue;
        if (pos != (int)tokens.size())
        {
            setError("多余的输入", pos < (int)tokenStart.size() ? tokenStart[pos] : (int)s.size());
            continue;
        }
        if (!isfinite(x0))
        {
            setError("初值超出范围", -1);
            continue;
        }
        tokens.assign(allTok.begin() + 2, allTok.begin() + comma);
        tokenStart.assign(allStart.begin() + 2, allStart.begin() + comma);
        pos = 0;
        double root = 0;
        string rmsg;
        int rpos = -1;
        if (!newton(x0, root, rmsg, rpos)) { setError(rmsg, rpos); continue; }
        lastAns = root;
        cout << formatNumber(root) << endl;
        addHistory(orig);
        continue;
    }
    if (s.size() >= 2 && s[0] == 'y' && s[1] == '=')
    {
        tokens.erase(tokens.begin(), tokens.begin() + 2);  
        tokenStart.erase(tokenStart.begin(), tokenStart.begin() + 2);
        samplePlot();
        if (pts.empty())
        {
            setError(errMsg.empty() ? "表达式无法求值" : errMsg, errMsg.empty() ? -1 : errPos);
            continue;
        }
        drawPlot();
        if (isatty(STDIN_FILENO))
        {
            cout << "[←/→ 平移  +/- 缩放  q 退出]" << endl;
            plotKeys();
        }
        addHistory(orig);
        continue;
    }
    if (tokens.size() >= 2 && tokens[1] == "=")
    {
            string name = tokens[0];
            if (!isLetter(tokens[0][0]))
            { setError("赋值左边必须是变量名", tokenStart[0]); continue; }
            if (isReserved(name))
            { setError("变量名错误 " + name, tokenStart[0]); continue; }
            pos = 2;
            double v = parseExpr();
            if (hasError) continue;
            if (pos != (int)tokens.size())
            { setError("多余的输入", pos < (int)tokenStart.size() ? tokenStart[pos] : (int)s.size()); continue; }
            if (!isfinite(v)) { setError("结果超出范围", (int)s.size()); continue; }
            vars[name] = v;
            lastAns = v;
            cout << formatNumber(v) << endl;
            addHistory(orig);
            continue;
            }
        double r = parseExpr();
    if (hasError) continue;
    if (pos != (int)tokens.size())
        setError("多余的输入", pos < (int)tokenStart.size() ? tokenStart[pos] : (int)s.size());
    else if (!isfinite(r))
        setError("结果超出范围", (int)s.size());
    else 
    { 
    lastAns = r;
    cout << formatNumber(r) << endl;
    addHistory(orig);
    }
}
}

double parsePrimary()
{
    if (pos >= (int)tokens.size())
    {
    setError("表达式不完整", (int)s.size());
    return 0;
    }
    if (tokens[pos] == "(")
    {
    pos ++;
    double v = parseExpr();
    if (hasError) return 0;
    if (pos < (int)tokens.size() && tokens[pos] == ")")
        pos ++;
    else
    {
        setError("缺少右括号", (int)s.size());
        return 0;
    }
    return v;
    }
    if (isLetter(tokens[pos][0]))
    {
        string name = tokens[pos];
        int namePos = tokenStart[pos];
        pos ++;
        if (pos < (int)tokens.size() && tokens[pos] == "(")
        {
            pos ++;
            double arg = parseExpr();
            if (hasError) return 0;
            if (pos < (int)tokens.size() && tokens[pos] == ")")
                pos ++;
            else
            {
                setError("缺少右括号", (int)s.size());
                return 0;
            }
            return applyFunction(name, arg, namePos);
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
        pos ++;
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
        pos ++;
        double r = parseUnary();
        if (op == "*") v = v * r;
        else
        {
            if (r == 0) { setError("除数为零", opPos); return 0; }
            v = v / r;
        }
    }
    return v;
}

double parseExpr()
{
    double v = parseTerm();
    while (pos < (int)tokens.size() && (tokens[pos] == "+" || tokens[pos] == "-"))
    {
        string op = tokens[pos];
        pos ++;
        double r = parseTerm();
        if (op == "+") v = v + r;
        else           v = v - r;
    }
    return v;
}
double parseUnary()
{
    if (pos < (int)tokens.size() && tokens[pos] == "-")
    {
        pos ++;
        return -parseUnary();
    }
    if (pos < (int)tokens.size() && tokens[pos] == "+")
    {
        pos ++;
        return parseUnary();
    }
    return parsePower();
}
double parsePower()
{
    double v = parsePrimary();
    if (pos < int(tokens.size()) && tokens[pos]== "^")
    {
        pos ++;
        double u = parseUnary();
        v = pow(v,u);
    }
    return v;
}
