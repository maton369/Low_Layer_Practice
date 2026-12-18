cat << E
home is $HOME
  indented
E
cat << "E"
$HOME literal
E
cat << E | wc -l
1
2
E
