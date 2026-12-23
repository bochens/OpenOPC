"""What the mechanical checks need to know about OpenOPC Micro."""
STEP_FILE = "micro/cad/openopc_micro.step"
SKIP = ["Laser light"]
THREADS = ("screw", "insert", "nut")
STEPS, PRINTED, FITS = [], {}, []
