# 1 MiB を出力する CGI（pipe の大きさ 64 KiB を超える。サーバーが読みながら待つ）
import sys
sys.stdout.write("Content-Type: application/octet-stream\r\n\r\n")
sys.stdout.write("x" * (1024 * 1024))
