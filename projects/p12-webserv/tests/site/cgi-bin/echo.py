# 環境変数と標準入力を、そのまま返す CGI
import os, sys
body = sys.stdin.read()
print("Content-Type: text/plain")
print()
for key in ("REQUEST_METHOD", "QUERY_STRING", "CONTENT_LENGTH", "SCRIPT_NAME", "HTTP_HOST", "GATEWAY_INTERFACE"):
    print(f"{key}={os.environ.get(key, '')}")
print(f"CWD={os.path.basename(os.getcwd())}")
print(f"BODY={body}")
