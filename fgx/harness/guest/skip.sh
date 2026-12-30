# sh /root/skip MAC-ADDRESS|- [TYRIAN'S OPTIONS]: Assassin three times at the pace of a
# game, by what is done about ticks that are late (tyrian -F): nothing, making up
# for them, and leaving out pictures too.  With -S SLOT the keyboard is asked as
# seldom as in a game with a pad.  Each tick's time is sent to the address, where
# something has to listen on port 9000 (or $PORT) and to hang up when no more comes
if [ $# -lt 1 ]; then
	echo "usage: sh /root/skip MAC-ADDRESS|- [-S SLOT]"
	exit 1
fi
MAC=$1
shift
OUT=/root/skip.txt
cat /etc/build > $OUT
df / >> $OUT
for n in off 0 3
do
	case $n in
	off) echo "1 of 3: late is late"; F=;;
	0) echo "2 of 3: -F 0, lost time is made up"; F="-F 0";;
	3) echo "3 of 3: -F 3, and up to one picture in 3 left out"; F="-F 3";;
	esac
	sleep 3
	TYR_REAL=1 TYR_TIMES=1 TYR_DEMO=2 /root/tyrian -x -j $F $* -t /root/levels > /root/show.txt 2>&1
	grep 'of play' /root/show.txt
	echo "=== skip $n $*" >> $OUT
	cat /root/show.txt /root/tyr_frames.txt /root/tyr_card.txt >> $OUT
done
sync
if [ $MAC != - ]; then
	echo "sending $OUT to $MAC"
	nc $MAC ${PORT-9000} < $OUT && echo "done"
fi
