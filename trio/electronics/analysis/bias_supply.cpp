// Bias supply of the avalanche sensor, switch by switch: LT8365 boost, diode pump that doubles the voltage, two RC filters.
// Data sheet values: 1.6 V feedback, 75 uA/V error amplifier with 7 uA limit, 400 kHz, 2 uA soft start, 0.7 ohm switch,
// 1.5 A least current limit, 100 ns least off time. Assumed (not in the data sheet): 2 A per volt from VC above 0.7 V to
// switch current, and a smallest current peak of 0.25 A below which the chip skips pulses.
// build: g++ -O2 -o bias_supply bias_supply.cpp    run: ./bias_supply HV_SET_volts load_uA css_uF
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>
int main(int c, char **v) {
  double set = atof(v[1]), load = atof(v[2]) * 1e-6, css = atof(v[3]) * 1e-6;
  const double dt = 5e-9, T = 1 / 400e3, L = 10e-6, vd = .7, rsw = .7, rl = .13;
  // ceramic capacitors lose value under voltage: 250 V X7T parts at 90 to 180 V keep roughly half
  const double cin = 6e-6, c1 = 130e-9, cf = 130e-9, craw = 90e-9, cf1 = 50e-9, cout = 50e-9;
  double vin = 12, il = 0, v1 = 11, vf = 11, raw = 11, f1 = 11, out = 11, vc = 0, vz = 0, ss = 0, ctl = set, t = 0;
  bool on = false, run = true; double tc = 0, peak = 0, lo = 1e9, hi = 0, olo = 1e9, ohi = 0, vmin = 12, top = 0, t95 = -1, pin = 0, npulse = 0; int uv = 0;
  double tend = 1.6; double goal = 1.6 + 998e3 * (1.6 / 11.3e3 + (1.6 - set) / 38.7e3);
  for (long i = 0; t < tend; i++, t += dt) {
    double fb = (raw / 998e3 + ctl / 28.7e3) / (1 / 998e3 + 1 / 11.3e3 + 1 / 28.7e3);
    if (run && vin < 2.7) { run = false; uv++; ss = 0; vc = vz = 0; on = false; }
    if (!run && vin > 6) run = true;                 // EN is held high by the processor
    if (run) {
      ss = std::min(ss + 2e-6 * dt / css, 3.);
      double ref = 1.6, ie = std::clamp(75e-6 * (ref - fb), -7e-6, 7e-6) - vc / 2.5e6;
      double iz = (vc - vz) / 33e3; vz += iz * dt / 2.2e-9; vc += (ie - iz) * dt / 47e-12;
      vc = std::clamp(vc, 0., std::min(1.7, ss + .1));
      tc += dt;
      if (tc >= T) { tc -= T; peak = std::min(2 * (vc - .7), 1.5); if (vc > .7) { peak = std::max(peak, .25); on = true; npulse++; } }
      if (on && (il >= peak || tc > T - 100e-9)) on = false;
    }
    double sw;                                        // switch node
    if (on) { sw = il * rsw; double q = (v1 - vd - vf - 0) ; if (q > 0) { double iq = q / 2.; vf += iq * dt / cf; v1 -= iq * dt / c1; } il += (vin - sw - il * rl) / L * dt; }
    else if (il > 0) { sw = v1 + vd; double other = raw + vd - vf; bool pump = other < sw; if (pump) sw = other;
      if (pump) { vf -= il * dt / cf; raw += il * dt / craw; } else v1 += il * dt / c1;
      il += (vin - sw - il * rl) / L * dt; if (il < 0) il = 0; }
    vin += ((12 - vin) / 100 - il) * dt / cin;
    raw -= ((raw - fb) / 998e3 + (raw - f1) / 10e3) * dt / craw; f1 += ((raw - f1) - (f1 - out)) / 10e3 * dt / cf1;
    out += ((f1 - out) / 10e3 - out / 10.1e6 - load) * dt / cout; ctl += ((set - ctl) / 10e3 + (fb - ctl) / 28.7e3) * dt / 1e-6;
    vmin = std::min(vmin, vin); top = std::max(top, raw); if (t95 < 0 && out > .98 * goal) t95 = t;
    if (t > tend - .1) { lo = std::min(lo, raw); hi = std::max(hi, raw); olo = std::min(olo, out); ohi = std::max(ohi, out); pin += (12 - vin) / 100 * 12 * dt / .1; }
  }
  printf("set %.2f V, load %.1f uA, soft start %.2f uF: goal %.1f V, out %.2f V, highest %.1f V, 98%% after %.0f ms, lowest input %.1f V, restarts %d, ripple before filter %.0f mV, at the plug %.3f mV, input %.0f mW, switch node %.0f V\n",
         set, load * 1e6, css * 1e6, goal, (olo + ohi) / 2, top, t95 * 1e3, vmin, uv, (hi - lo) * 1e3, (ohi - olo) * 1e3, pin * 1e3, v1 + vd);
}
