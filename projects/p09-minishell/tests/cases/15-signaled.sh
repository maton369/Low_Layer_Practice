sh -c 'kill -TERM $$'
echo $?
sh -c 'kill -INT $$' | cat
echo $?
