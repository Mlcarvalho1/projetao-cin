import time
import os

Import("env")

def wait_for_port(source, target, env):
    port = env.GetProjectOption("monitor_port", "/dev/ttyACM0")
    print(f"[post-upload] waiting for {port} to appear...")
    for _ in range(100):         # up to 10 s in 100 ms steps
        if os.path.exists(port):
            print(f"[post-upload] {port} ready")
            return
        time.sleep(0.1)
    print(f"[post-upload] {port} did not appear in 10 s — monitor may fail")

env.AddPostAction("upload", wait_for_port)
