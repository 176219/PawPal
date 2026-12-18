"""Check this project's Telegram bot without printing its credentials."""
import json
from email.utils import parsedate_to_datetime
import re
import secrets
import sys
import time
from pathlib import Path
from urllib.request import urlopen
from urllib.parse import urlencode
from urllib.error import HTTPError

config = Path(__file__).resolve().parents[1] / "pawpal_v3" / "secrets.h"

def settings():
    data = config.read_text(encoding="ascii")
    token = re.search(r'BOT_TOKEN\[\] = "(\d+:[\w-]+)"', data)
    chat = re.search(r'CHAT_ID\[\] = "(\d*)"', data)
    if not token or not chat:
        raise ValueError("Run Set-Telegram.ps1 first")
    return token[1], chat[1]

def api(token, method, *, return_time=False, **params):
    try:
        with urlopen("https://api.telegram.org/bot" + token + "/" + method,
                     data=urlencode(params).encode(), timeout=15) as response:
            result = json.load(response)
            if return_time:
                timestamp = parsedate_to_datetime(response.headers["Date"]).timestamp()
    except HTTPError as error:
        raise RuntimeError("Telegram HTTP " + str(error.code)) from None
    except Exception:
        raise RuntimeError("Telegram connection failed") from None
    if not result.get("ok"):
        raise RuntimeError("Telegram declined the request")
    return (result["result"], timestamp) if return_time else result["result"]

def main():
    token, chat = settings()
    print("Bot verified: @" + api(token, "getMe")["username"], flush=True)
    if api(token, "getWebhookInfo").get("url"):
        sys.exit("Existing webhook detected. Polling not started.")
    if chat:
        info = api(token, "getChat", chat_id=chat)
        if info["type"] != "private" or str(info["id"]) != chat:
            sys.exit("Private chat verification failed")
        print("Private chat verified")
        return
    if "--pair" not in sys.argv:
        sys.exit("Private chat pairing needed")
    code = "/pair_" + secrets.token_hex(6)
    print("Send in the bot's private chat: " + code, flush=True)
    start = time.monotonic()
    while time.monotonic() - start < 180:
        for update in api(token, "getUpdates", timeout=3):
            msg = update.get("message", {})
            dest = msg.get("chat", {})
            if msg.get("text") == code and dest.get("type") == "private" and dest.get("id") == msg.get("from",{}).get("id"):
                if settings() != (token, ""):
                    sys.exit("Settings changed")
                data = config.read_text(encoding="ascii")
                config.write_text(data.replace('CHAT_ID[] = ""', 'CHAT_ID[] = "' + str(dest["id"]) + '"'), encoding="ascii")
                print("Private chat paired")
                return
        time.sleep(1)
    sys.exit("Pairing expired")

if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError) as error:
        sys.exit(str(error))
