# FOC 内核

自研 FOC 算法，硬件无关。板级适配在 `firmware/board/`，应用状态机在 `firmware/app/`。

## 本轮内容

| 模块 | 作用 |
|------|------|
| `foc_svpwm` | αβ 电压 + Vdc → U/V/W 占空比，开环/闭环可复用 |
| `foc_openloop` | 电频率 [Hz]、电压幅值 [V]，每 PWM 周期推进电角度 |

开环矢量：\(V_\alpha = V\cos\theta\)，\(V_\beta = V\sin\theta\)，再经 SVPWM 输出三相占空比。
