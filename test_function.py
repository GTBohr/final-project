import math
import os
import random
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CALC = os.path.join(HERE, "calc")

FUNCS = {
    "sin": math.sin, "cos": math.cos, "tan": math.tan,
    "asin": math.asin, "acos": math.acos, "atan": math.atan,
    "log": math.log10, "ln": math.log, "exp": math.exp,
    "sqrt": math.sqrt, "abs": abs,
    "floor": lambda x: float(math.floor(x)),
    "ceil": lambda x: float(math.ceil(x)),
}
CONSTS = {"pi": math.pi, "e": math.e}

def run_calc(lines):
    p = subprocess.run(
        [CALC],
        input="\n".join(lines) + "\n",
        capture_output=True,
        text=True,
        cwd=HERE,
        timeout=30,
    )
    return p.returncode, p.stdout

def positive_number():
    return f"{random.uniform(0.5, 9.5):.3f}"

def number():
    return f"{random.uniform(-9.5, 9.5):.3f}"

def gen(depth):
    if depth <= 0 or random.random() < 0.25:
        r = random.random()
        if r < 0.08:
            return "pi"
        if r < 0.16:
            return "e"
        return number()

    r = random.random()
    if r < 0.50:
        op = random.choice(["+", "-", "*", "/"])
        left = gen(depth - 1)
        right = positive_number() if op == "/" else gen(depth - 1)
        return f"({left}{op}{right})"
    if r < 0.62:
        return f"(-{gen(depth - 1)})"
    if r < 0.75:
        base = positive_number()
        exp = random.choice(["-2", "-1", "0", "1", "2", "3"])
        return f"({base}^{exp})"

    fn = random.choice([
        "sin", "cos", "tan", "abs", "floor", "ceil",
        "sqrt", "ln", "log", "exp", "asin", "acos",
    ])
    if fn in ("sqrt", "ln", "log"):
        return f"{fn}({positive_number()})"
    if fn in ("asin", "acos"):
        return f"{fn}({random.uniform(-0.99, 0.99):.3f})"
    if fn == "exp":
        return f"exp({random.uniform(-3, 3):.3f})"
    if fn == "tan":
        return f"tan({random.uniform(-1, 1):.3f})"
    return f"{fn}({gen(depth - 1)})"

def py_eval(expr):
    code = expr.replace("^", "**")
    env = dict(FUNCS)
    env.update(CONSTS)
    return float(eval(code, {"__builtins__": {}}, env))

def rel_err(a, b):
    return abs(a - b) / max(1.0, abs(b))

def near(a, b, tol=1e-9):
    return rel_err(a, b) < tol

def test_random(n=100):
    exprs = [gen(4) for _ in range(n)]
    code, out = run_calc(exprs)
    if code != 0:
        print(f"  [FAIL] ./calc 退出码 {code}")
        return False
    got = [l.strip() for l in out.splitlines() if l.strip()]
    if len(got) != n:
        print(f"  [FAIL] 期望 {n} 行输出，实际 {len(got)} 行")
        return False

    fails = 0
    worst = 0.0
    for expr, g in zip(exprs, got):
        try:
            want = py_eval(expr)
            val = float(g)
        except Exception as ex:
            print(f"  [FAIL] {expr}  C++ 输出={g!r}  Python 异常={ex}")
            fails += 1
            continue
        err = rel_err(val, want)
        worst = max(worst, err)
        if not near(val, want):
            print(f"  [FAIL] {expr}\n         C++={val!r}  Python={want!r}  相对误差={err:.3e}")
            fails += 1
    print(f"  随机 {n} 例：通过 {n - fails}/{n}，最大相对误差 {worst:.3e}")
    return fails == 0

def test_fixed():
    cases = [
        ("2+3*4", 14),
        ("(2+3)*4", 20),
        ("2^3^2", 512),
        ("-2^2", -4),
        ("2^-1", 0.5),
        ("2--3", 5),
        ("sin(pi/2)", 1),
        ("cos(0)", 1),
        ("log(1000)", 3),
        ("ln(e)", 1),
        ("sqrt(16)", 4),
        ("abs(-3.5)", 3.5),
        ("floor(2.7)", 2),
        ("ceil(2.1)", 3),
    ]
    exprs = [c[0] for c in cases]
    code, out = run_calc(exprs)
    got = [l.strip() for l in out.splitlines() if l.strip()]
    ok = code == 0 and len(got) == len(cases)
    fails = 0
    if not ok:
        print(f"  [FAIL] 输出行数不匹配：{got}")
        return False
    for (expr, want), g in zip(cases, got):
        val = float(g)
        if not near(val, want):
            print(f"  [FAIL] {expr}  C++={val!r}  期望={want!r}")
            fails += 1
    print(f"  固定 {len(cases)} 例：通过 {len(cases) - fails}/{len(cases)}")
    return fails == 0

def test_root():
    cases = [
        ("root(x^2-2, 1)", math.sqrt(2)),
        ("root(cos(x)-x, 0.5)", 0.7390851332151607),
        ("root(exp(x)-2, 0)", math.log(2)),
        ("root(x^3-2*x-5, 2)", 2.0945514815423265),
        ("root(sqrt(x)-1.5, 1)", 2.25),
        ("root(ln(x)-1, 2)", math.e),
    ]
    exprs = [c[0] for c in cases]
    code, out = run_calc(exprs)
    got = [l.strip() for l in out.splitlines() if l.strip()]
    fails = 0
    if code != 0 or len(got) != len(cases):
        print(f"  [FAIL] 求根输出异常：{got}")
        return False
    for (expr, want), g in zip(cases, got):
        val = float(g)
        if not near(val, want):
            print(f"  [FAIL] {expr}  C++={val!r}  期望={want!r}")
            fails += 1
    code, out = run_calc(["root(x^2-2, 1)", "ans"])
    nums = []
    for l in out.splitlines():
        try:
            nums.append(float(l.strip()))
        except ValueError:
            pass
    if code != 0 or len(nums) != 2 or not near(nums[0], nums[1]):
        print(f"  [FAIL] 求根后 ans 更新异常：{out!r}")
        fails += 1

    bad = [
        "root(x^2+1, 1)",
        "root(1/x, 0.5)",
        "root(x^2-2)",
        "root(x^2-2, 1)+1",
        "root(, 1)",
        "root(x^2-2, )",
    ]
    for expr in bad:
        code, out = run_calc([expr])
        if code != 0 or "错误" not in out:
            print(f"  [FAIL] {expr!r} 未正确报错，输出={out!r}")
            fails += 1
    total = len(cases) + 1 + len(bad)
    print(f"  求根 {len(cases)} 正例 + 1 ans 检查 + {len(bad)} 反例：通过 {total - fails}/{total}")
    return fails == 0

def test_deg_rad():
    code, out = run_calc(["deg", "sin(30)", "rad", "sin(pi/2)"])
    nums = []
    for l in out.splitlines():
        l = l.strip()
        if not l:
            continue
        try:
            nums.append(float(l))
        except ValueError:
            pass
    ok = code == 0 and len(nums) == 2 and near(nums[0], 0.5) and near(nums[1], 1.0)
    print(f"  DEG/RAD：{'通过' if ok else '失败'}  数值={nums}")
    return ok

def test_errors():
    bad = [
        "1/0", "(1+2", "1+2)", "sqrt(-1)", "sinn(1)", "log(0)",
        "1+*2", "@", "2^", "1..2", "()", "asin(2)", "pi = 3",
    ]
    fails = 0
    for expr in bad:
        code, out = run_calc([expr])
        if code != 0:
            print(f"  [FAIL] {expr!r} 程序退出码 {code}（崩溃）")
            fails += 1
        elif "错误" not in out:
            print(f"  [FAIL] {expr!r} 没有报错，输出={out!r}")
            fails += 1
        elif "列" not in out or "^" not in out:
            print(f"  [FAIL] {expr!r} 报错缺少位置，输出={out!r}")
            fails += 1
    code, out = run_calc(["1/0", "ans", "2+3"])
    nums = []
    for l in out.splitlines():
        l = l.strip()
        try:
            nums.append(float(l))
        except ValueError:
            pass
    if code != 0 or nums != [0.0, 5.0]:
        print(f"  [FAIL] 报错后继续计算异常：输出={out!r}")
        fails += 1
    print(f"  非法输入 {len(bad)} 例：通过 {len(bad) - fails}/{len(bad)}（另含报错后恢复）")
    return fails == 0

def main():
    seed = 20261217
    if "--seed" in sys.argv:
        seed = int(sys.argv[sys.argv.index("--seed") + 1])
    random.seed(seed)

    if not os.path.exists(CALC):
        print(f"找不到 {CALC}，请先在 {HERE} 下执行 make")
        return 2

    print(f"=== calc 自动测试 (seed={seed}) ===")
    results = [
        ("固定用例", test_fixed()),
        ("求根", test_root()),
        ("DEG/RAD", test_deg_rad()),
        ("随机 100 例", test_random(100)),
        ("非法输入", test_errors()),
    ]
    print("=== 汇总 ===")
    all_ok = True
    for name, ok in results:
        print(f"  {name}: {'通过' if ok else '失败'}")
        all_ok = all_ok and ok
    print("全部通过" if all_ok else "存在失败项")
    return 0 if all_ok else 1

if __name__ == "__main__":
    sys.exit(main())
