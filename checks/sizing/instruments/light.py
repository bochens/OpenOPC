"""OpenOPC Light, detector board 3 and the housing in light/cad."""
from common import Instrument

ins = Instrument("OpenOPC Light", claimed=(0.3, 10))
put = ins.put
ins.flow = put("sampled air", 1.0, "drawn", "set by the flow meter", "cm3/s")
ins.stream_mm = put("air stream", 0.8, "drawn", "inlet nozzle", "mm")
ins.speed = put("air speed, mean", 2.12, "calculated", "airflow simulation", "m/s")
ins.speed_range = put("air speed, slowest and fastest place", (1.86, 2.35), "calculated", "airflow simulation", "m/s")
ins.lasers = [dict(name="red", nm=658,
                   power_w=put("laser power at the air", 0.054, "calculated", "62 mW at 130 mA, lenses 0.97 and 0.92, slits 0.98 (slits assumed)", "W"),
                   across_mm=put("light sheet, half across", 1.04, "calculated", "4.02 mm collimator, diode's typical spread", "mm"),
                   thick_um=put("light sheet, half thickness", 18.4, "calculated", "50 mm cylinder lens", "um"))]
ins.detectors = [dict(name="photodiode", map="light_map.npz", stray_traced_w=put("stray light, traced", 0.15e-9, "calculated", "ray trace of the drawn parts with a dusty lens and glass, ../light_stray.py", "W"),
                      amps={"red": put("photodiode", 0.40, "data sheet", "BPW34 curve at 658 nm", "A/W")},
                      rf=put("feedback resistor", 499e3, "drawn", "schematic", "ohm"), cf=put("feedback capacitor", 2e-12, "drawn", "schematic", "F"),
                      cin=put("input capacitance", 48e-12, "data sheet", "BPW34 at 1 V, 38 pF, plus amplifier and board 10 pF", "F"),
                      en=put("amplifier voltage noise", 5e-9, "data sheet", "OPA365", "V/rtHz"),
                      gbw=put("amplifier speed", 50e6, "data sheet", "OPA365 gain bandwidth", "Hz"),
                      poles=[put("filter", 640e3, "drawn", "schematic", "Hz")],
                      full_a=put("largest photocurrent", 4.0e-6, "calculated", "low gain path, 0.499 V/uA, 2 V of room", "A"))]
put("slits pass", 0.98, "assumed", "no measurement")
put("collection", "ray trace of the drawn mirror, nozzle, tubes and photodiode (map_light.py)", "drawn", "mirror reflects 0.85")
ins.find = put("finding filter, samples added up", (8, 8), "drawn", "firmware/core/detector.c")
ins.measure = put("height filter, samples added up", (4,), "drawn", "firmware/core/detector.c")
ins.floor_a = put("lowest threshold", 0.2e-9, "drawn", "firmware/core/config.c", "A")
ins.sample_hz = put("samples per second", 1e6, "drawn", "processor's converter", "1/s")
ins.size_rule, ins.size_channel = "table", 0
