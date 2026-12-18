cat < nofile
echo $?
cat < nofile | echo still
echo $?
echo x > nodir/f
echo $?
