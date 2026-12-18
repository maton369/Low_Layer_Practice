export A=1 B
env | grep -c "^A=1$"
env | grep -c "^B"
export | grep -E "declare -x (A|B)"
unset A
env | grep -c "^A="
export =bad
echo $?
export 1A=x
echo $?
export A=2 | true
echo "[$A]"
