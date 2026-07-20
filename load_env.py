import os
import sys
import SCons.Script

sys.stdout.write("\n>>> SCRIPT RUNNING: INJECTING MACROS <<<\n")
sys.stdout.flush()

env = SCons.Script.DefaultEnvironment()

if os.path.exists(".env"):
    with open(".env", "r") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            if "=" in line:
                key, val = line.split("=", 1)
                key = key.strip()
                val = val.strip().strip("'\"")

                # This safely forces the compiler to treat the value as a string literal
                macro_value = f'\\"{val}\\"'
                env.Append(CPPDEFINES=[(key, macro_value)])
                sys.stdout.write(f" Injected Macro: {key}\n")
    sys.stdout.write(">>> INJECTION COMPLETE <<<\n\n")
    sys.stdout.flush()
