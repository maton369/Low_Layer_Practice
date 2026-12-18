mkdir sub
cd sub
pwd | sed "s|.*/||"
cd ..
cd nonexistent
echo $?
cd sub extra
echo $?
cd / | true
pwd | sed "s|.*/||" | grep -c sub
