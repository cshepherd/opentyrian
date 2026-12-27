# sh /root/show N: a level flown by the machine, for what the card draws there
case "$1" in
[1-5]) ;;
*)	echo "usage: sh /root/show N"
	echo "1 Savara V, water     2 Assassin, lava and the headlight"
	echo "3 Lava Run, lava      4 Eyespy, the other way up"
	echo "5 Ice Exit, ice"
	exit 1;;
esac
TYR_DEMO=$1 /root/tyrian -x -j -t /root/levels > /root/show.txt 2>&1
tail -1 /root/show.txt
