# strlen を呼んだときに、実際にどの関数に入るかを見る。
set pagination off
break main
run
break strlen
continue
info symbol $pc
x/4i $pc
