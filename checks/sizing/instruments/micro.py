"""OpenOPC Micro, the version with two fold mirrors and one ordinary photodiode."""
from common import Instrument, cone

ins = Instrument("OpenOPC Micro", claimed=(0.3, 40))
put = ins.put
ins.speed = put("air speed", 4.0, "calculated", "fan curve and slot", "m/s")
ins.flow = put("sampled air", 6.4, "calculated", "slot area times speed", "cm3/s")
ins.stream_mm = put("slot across the light", 0.8, "drawn", "slot", "mm")
ins.stream_along_mm = put("slot along the laser", 2.0, "drawn", "slot", "mm")
ins.lasers = [dict(name="red", nm=658,
                   power_w=put("laser power at the air", 0.042, "calculated", "62 mW at 130 mA, lenses 0.97 and 0.92, slits 0.98, two mirrors 0.88 (mirrors and slits assumed)", "W"),
                   across_mm=put("light sheet, half across", 1.04, "calculated", "4.02 mm collimator, diode's typical spread", "mm"),
                   thick_um=put("light sheet, half thickness", 18.4, "calculated", "50 mm cylinder lens", "um"))]
ins.detectors = [dict(name="photodiode", sees=cone((0.5, 0.8660254, 0), 30.3, 0.92**2),
                      amps={"red": put("photodiode", 0.40, "data sheet", "BPW34 curve at 658 nm", "A/W")},
                      rf=put("feedback resistor", 499e3, "drawn", "schematic", "ohm"), cf=put("feedback capacitor", 2.5e-12, "drawn", "2 pF and 0.5 pF of board", "F"),
                      cin=put("input capacitance", 37e-12, "data sheet", "BPW34 at 5 V, 25 pF, plus amplifier and board 12 pF", "F"),
                      en=put("amplifier voltage noise", 5e-9, "data sheet", "OPA365", "V/rtHz"), gbw=put("amplifier speed", 50e6, "data sheet", "OPA365 gain bandwidth", "Hz"),
                      poles=[put("filter", 640e3, "drawn", "schematic", "Hz")],
                      full_a=put("largest photocurrent", 60e-6, "calculated", "low gain path, detector board", "A"))]
put("slits pass", 0.98, "assumed", "no measurement")
put("each fold mirror reflects", 0.88, "assumed", "low-cost aluminium mirrors")
put("each lens passes", 0.92, "assumed", "uncoated")
put("collection", "two 12 mm lenses, 60 degrees, half-angle 30.3, 0.92 each", "calculated", "ray trace of the lenses; 0.92 is assumed")
ins.find = put("finding filter, samples added up", (4, 4), "assumed", "Light's firmware, shorter sums for a shorter flash")
ins.measure = put("height filter, samples added up", (2,), "assumed", "Light's firmware, shorter sums for a shorter flash")
ins.floor_a = put("lowest threshold", 0.0, "assumed", "Light's firmware has 1 nA; this one must set its own", "A")
ins.sample_hz = put("samples per second", 1e6, "drawn", "processor's converter", "1/s")
ins.size_rule, ins.size_channel = "table", 0
