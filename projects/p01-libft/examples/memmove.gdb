# ft_memmove(buf + 2, buf, 4) で、6 個の箱（buf[0]〜buf[5]）が書き換わるたびに止まって表示する。
set pagination off
set print repeats 0
break ft_memmove
run
printf "n = %lu、dst − src = %ld\n", n, (char *)dst - (char *)src
x/6c src
# src から 6 バイトの範囲を見張る（-l は「この番地を」の意味。変数の有効範囲が終わっても見張る）
watch -l *(char (*)[6])src
continue
continue
continue
continue
delete
finish
