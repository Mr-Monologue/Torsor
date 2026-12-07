# FOC 内核

自研 FOC 算法，硬件无关。板级适配在 `firmware/board/`，应用状态机在 `firmware/app/`。

## 本轮内容

| 模块 | 作用 |
|------|------|
| `foc_transform` | Clarke / Park / 逆 Park；电流 [A]、电压 [V]、电角度 [rad] |
| `foc_svpwm` | αβ 电压 + Vdc → U/V/W 占空比，开环/闭环可复用 |
| `foc_openloop` | 电频率 [Hz]、电压幅值 [V]，每 PWM 周期推进电角度 |

开环矢量：\(V_\alpha = V\cos\theta\)，\(V_\beta = V\sin\theta\)，再经 SVPWM 输出三相占空比。本轮变换调用链在主机止于 `Foc_Svpwm_Run`，尚未接入板上电流闭环。

## 坐标轴约定

下图取电角度 θ = 0 rad，与下面的 V/W 交换算例共用坐标。电角度增加时，d 和 q 一起逆时针转动，三相轴、α 和 β 固定。

```text
                  +β, +q
                     ↑
     +V (120°) ↖     |
                 \   |
                   \ |
                     O────────→ +U, +α, +d (0°)
                   /
                 /
     +W (240°) ↙
```

- 相序 U → V → W；α 与 U 同向。
- 正电角度 θ 从 α 转向 β（图中逆时针）。
- d 在 θ 处；q 沿正方向超前 d 90°。
- 幅值不变 Clarke：\(\alpha=(2U-V-W)/3\)，\(\beta=(V-W)/\sqrt{3}\)。
- Park：\(d=\alpha c+\beta s\)，\(q=-\alpha s+\beta c\)（\(c=\cos\theta\)，\(s=\sin\theta\)）。
- 逆 Park：\(\alpha=d c-q s\)，\(\beta=d s+q c\)。

## V/W 交换手算（旋转方向与符号）

取 \(\theta=0\)，\(U=0\)，\(V=+\sqrt{3}/2\,\mathrm{A}\)，\(W=-\sqrt{3}/2\,\mathrm{A}\)：

\[
\alpha=\frac{0-V-W}{3}=0,\quad
\beta=\frac{V-W}{\sqrt{3}}=1\,\mathrm{A}
\Rightarrow (I_d,I_q)=(0,+1)\,\mathrm{A}
\]

仅交换 V/W 后 \(\beta=-1\,\mathrm{A}\)，得 \((I_d,I_q)=(0,-1)\,\mathrm{A}\)。

另取 \(\theta=+\pi/2\)、\((I_\alpha,I_\beta)=(1,0)\,\mathrm{A}\)：\(c=0\)、\(s=1\)，得 \((I_d,I_q)=(0,-1)\,\mathrm{A}\)。该项单独约束“正角度从 α 转向 β、q 超前 d”的旋转方向；若 Park 的 \(q\) 符号写反，本组会失败而往返自洽仍可能通过。

## 0.25 V 占空比对照（24 V 母线，经逆 Park → 真实 SVPWM）

| 输入 \((V_d,V_q)\) @ \(\theta=0\) | \(\alpha,\beta\) [V] | duty U / V / W |
|---|---|---|
| \((0.25,0)\) | \(0.25,0\) | \(0.5078125\) / \(0.4921875\) / \(0.4921875\) |
| \((0,0.25)\) | \(0,0.25\) | \(0.5\) / \(0.509021098\) / \(0.490978902\)（duty_V > duty_U > duty_W） |

第一组对应开环 ALIGN 算例，V/W 占空比相等，单独无法暴露 β 或 q 的符号错误；第二组用纯 \(V_q\) 打破该盲点。

## 主机验收入口

工作目录为仓库根。联编测试、新模块与现有 `foc_svpwm.c`：

```powershell
G:\QT\Tools\mingw1310_64\bin\gcc.exe -std=c11 -Wall -Wextra -O0 `
  -Ifirmware/foc -Ifirmware/tools `
  firmware/tools/foc_transform_test.c `
  firmware/foc/foc_transform.c `
  firmware/foc/foc_svpwm.c -lm `
  -o firmware/tools/foc_transform_test.exe
.\firmware\tools\foc_transform_test.exe
```

2026-12-03，以 `a806c97` 为基线，在主机上用 GCC 13.1.0 分别以 `-O0`、`-O2` 和 `-Wall -Wextra -Werror` 联编。两次均为 `FOC transform: 34/34 checks passed`，退出码 0。另在临时测试副本中交换传给 Clarke 的 V/W，正、反两组的 β 和 Iq 共 4 项均报错，退出码 1。
