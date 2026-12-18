#!/bin/sh
# make validate 専用: システムの hexdump -C を呼ぶだけの「正しいはずの実装」。テスト自体の誤りを見つけるため。
exec hexdump -C "$@"
