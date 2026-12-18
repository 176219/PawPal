"""Paired private chat only. Arming stays local to the controller."""
from pathlib import Path
import subprocess
import sys
import time
import serial
from serial.tools.list_ports import comports
from telegram_check import api, settings

commands = {"/status": b"status\n", "/faults": b"faults\n", "/history": b"history\n",
            "/calibration": b"calibration\n", "/feed_cat": b"feed_cat\n",
            "/disarm": b"disarm\n"}

def demo():
    exe = Path(__file__).resolve().parents[2] / "PawPal-Demo.exe"
    try:
        result = subprocess.run([str(exe), "--test"], capture_output=True,
                                text=True, check=True, timeout=5, creationflags=0x08000000)
        return "SIMULATION ONLY | No servo motion or real inventory changes.\n" + result.stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return "Simulation unavailable. No movement requested."

def read_board(port, command):
    port.reset_input_buffer()
    port.write(commands[command])
    time.sleep(.5)
    lines = port.read(port.in_waiting or 1).decode("ascii", "ignore").splitlines()
    lines = [line.strip() for line in lines if line.strip() and not line.startswith("[CAM]")]
    if command == "/status":
        lines = [line for line in lines if line.startswith(("[CAT]", "[SIM]")) and " | " in line]
        lines = [line.replace(", bot disabled", " (USB bridge)") for line in lines[-1:]]
    if command == "/feed_cat":
        if "Disarmed" in lines:
            return "Controller disarmed. No movement. Use /demo_cat for the simulation."
        if not lines:
            return "No confirmation. Check /history before retrying."
    return "\n".join(lines)[:1200] or "No readable controller response. Check COM10."

def bench_cycle(port):
    status=read_board(port,"/status")
    print("Before test:",status,flush=True)
    if not status.startswith("[CAT] IDLE DISARMED"):
        return "Test stopped. Check /status."
    try:
        port.reset_input_buffer()
        port.write(b"arm\n")
        time.sleep(.25)
        result=port.read(port.in_waiting or 1)
        if b"Armed for cat requests" not in result:
            print("Arm response:",repr(result[-100:]),flush=True)
            return "Arm rejected. Keep sensor clear."
        reply=read_board(port,"/feed_cat")
        time.sleep(2)
    finally:
        stop=read_board(port,"/disarm")
        after=read_board(port,"/status")
        print("After test:",stop,after,flush=True)
    print("Feed result:",reply,flush=True)
    return reply+"\n"+after

def serve(port, token, chat, bench=False):
    offset = 0
    _, started = api(token, "getMe", return_time=True)
    deadline=time.monotonic()+150 if bench else 0
    print("One test available for 150 seconds" if bench else "Polling",flush=True)
    while True:
        try:
            updates, server_time = api(token, "getUpdates", return_time=True, offset=offset, timeout=8)
            received = time.monotonic()
            for update in updates:
                offset = update["update_id"] + 1
                msg = update.get("message", {})
                dest = msg.get("chat", {})
                age = server_time - msg.get("date", 0) + (time.monotonic()-received)
                if (str(dest.get("id")) != chat or dest.get("type") != "private"
                        or str(msg.get("from", {}).get("id")) != chat
                        or not 0 <= age <= 60):
                    continue
                cmd = msg.get("text","").strip().lower()
                if not cmd.startswith("/"):
                    continue
                if cmd == "/feed_cat" and (msg["date"] <= started or age>10 or not msg.get("text","").strip()=="/feed_cat" or "forward_origin" in msg):
                    reply = "Ignored old or forwarded request. Type /feed_cat directly."
                elif cmd == "/demo_cat":
                    reply = demo()
                elif cmd == "/feed_cat" and time.monotonic()<deadline:
                    reply=bench_cycle(port)
                    if reply.startswith(("Arm rejected.", "Test stopped.")):
                        print("No cycle. Clear sensor and retry.",flush=True)
                    else:
                        deadline=0
                elif cmd in commands:
                    if cmd=="/disarm":
                        deadline=0
                    reply = read_board(port,cmd)
                else:
                    reply = "Commands\n" + "\n".join(commands) + "\n/demo_cat (simulation)"
                api(token,"sendMessage",chat_id=chat,text="PawPal | USB monitor\n"+reply)
                print("Replied to " + (cmd if cmd in commands else "help"),flush=True)
        except RuntimeError as error:
            print(str(error),flush=True)
            time.sleep(5)

def main():
    token,chat = settings()
    if not chat or api(token,"getChat",chat_id=chat)["type"]!="private":
        sys.exit("Pair a private chat first.")
    if api(token,"getWebhookInfo").get("url"):
        sys.exit("Existing webhook detected.")
    if not any(p.device=="COM10" and (p.vid,p.pid)==(0x10c4,0xea60) for p in comports()):
        sys.exit("Main controller not found on COM10.")
    port=serial.Serial(None,115200,timeout=.3,write_timeout=1)
    port.port="COM10"
    port.dtr=port.rts=False
    with port:
        time.sleep(2)
        for attempt in range(5):
            status=read_board(port,"/status")
            if status.startswith("[CAT] IDLE DISARMED"):
                break
            time.sleep(.5)
        else:
            sys.exit("Disarmed main controller not confirmed.")
        bench="--one-test" in sys.argv
        if bench:
            print(status,flush=True)
            if " CAT 0 |" in status:
                port.write(b"refill_cat\n")
                time.sleep(.6)
                print(read_board(port,"/status"),flush=True)
        print("USB bridge ready. Send /status.",flush=True)
        serve(port,token,chat,bench)

if __name__=="__main__":
    try:
        main()
    except (RuntimeError,OSError,ValueError) as error:
        sys.exit(str(error))
    except KeyboardInterrupt:
        pass
