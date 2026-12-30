# sh /root/skip MAC-ADDRESS|- [TYRIAN'S OPTIONS]: Assassin twice at the pace of a
# game: every picture drawn (tyrian -F 0), and up to one in 3 left out where it is
# late, as it is without -F.  Each tick's time is sent to the address, where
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
for n in 0 3
do
	case $n in
	0) echo "1 of 2: every picture";;
	3) echo "2 of 2: up to one picture in 3 left out";;
	esac
	sleep 3
	TYR_REAL=1 TYR_TIMES=1 TYR_DEMO=2 /root/tyrian -x -j -F $n $* -t /root/levels > /root/show.txt 2>&1
	grep 'of play' /root/show.txt
	echo "=== skip $n $*" >> $OUT
	cat /root/show.txt /root/tyr_frames.txt /root/tyr_card.txt >> $OUT
done
sync
if [ $MAC != - ]; then
	echo "sending $OUT to $MAC"
	nc $MAC ${PORT-9000} < $OUT && echo "done"
fi
