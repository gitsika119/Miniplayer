"""
One-time script to get your Spotify refresh token.
Run this ONCE on your computer. It will:
  1. Open your browser to log into Spotify
  2. Catch the redirect automatically
  3. Print your refresh token

You'll paste that refresh token into your ESP32 code later.
"""

import base64
import http.server
import threading
import urllib.parse
import webbrowser
import requests

CLIENT_ID = ""
CLIENT_SECRET = ""
REDIRECT_URI = "http://127.0.0.1:8888/callback"

SCOPES = "user-read-currently-playing user-read-playback-state user-modify-playback-state"

auth_code_holder = {}

class CallbackHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        params = urllib.parse.parse_qs(parsed.query)
        if "code" in params:
            auth_code_holder["code"] = params["code"][0]
            self.send_response(200)
            self.send_header("Content-type", "text/html")
            self.end_headers()
            self.wfile.write(b"<h2>Success! You can close this tab and return to your terminal.</h2>")
        else:
            self.send_response(400)
            self.end_headers()

    def log_message(self, format, *args):
        pass  # silence server logs

def main():
    if "PASTE_YOUR" in CLIENT_ID or "PASTE_YOUR" in CLIENT_SECRET:
        print("ERROR: Edit this file first and paste in your real CLIENT_ID and CLIENT_SECRET.")
        return

    # Step 1: open browser for user login/consent
    auth_url = (
        "https://accounts.spotify.com/authorize?"
        + urllib.parse.urlencode({
            "client_id": CLIENT_ID,
            "response_type": "code",
            "redirect_uri": REDIRECT_URI,
            "scope": SCOPES,
        })
    )
    print("Opening browser for Spotify login...")
    webbrowser.open(auth_url)

    # Step 2: run a tiny local server to catch the redirect
    server = http.server.HTTPServer(("127.0.0.1", 8888), CallbackHandler)
    thread = threading.Thread(target=server.handle_request)
    thread.start()
    thread.join()  # waits until one request is handled

    if "code" not in auth_code_holder:
        print("Something went wrong — no auth code received. Try again.")
        return

    auth_code = auth_code_holder["code"]

    # Step 3: exchange the auth code for tokens
    token_url = "https://accounts.spotify.com/api/token"
    auth_header = base64.b64encode(f"{CLIENT_ID}:{CLIENT_SECRET}".encode()).decode()
    headers = {
        "Authorization": f"Basic {auth_header}",
        "Content-Type": "application/x-www-form-urlencoded",
    }
    data = {
        "grant_type": "authorization_code",
        "code": auth_code,
        "redirect_uri": REDIRECT_URI,
    }
    response = requests.post(token_url, headers=headers, data=data)
    token_data = response.json()

    if "refresh_token" not in token_data:
        print("Error getting tokens:", token_data)
        return

    print("\n=== SUCCESS ===")
    print("Your refresh token (save this — you'll paste it into the ESP32 code):\n")
    print(token_data["refresh_token"])
    print("\nKeep this private — anyone with it can access your Spotify account.")

if __name__ == "__main__":
    main()