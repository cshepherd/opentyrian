# sh /root/skip [MAC-ADDRESS]: Assassin four times at the pace of a game, by what is
# done about ticks that are late (tyrian -F): nothing, making up for them, and
# leaving out pictures too.  With an address, each tick's time is sent there, where
# something has to listen on port 9000 (or $PORT) and to hang up when no more comes
OUT=/root/skip.txt
cat /etc/build > $OUT
df / >> $OUT
for n in off 0 3 2
do
	case $n in
	off) echo "1 of 4: as it was"; F=;;
	0) echo "2 of 4: -F 0, lost time is made up"; F="-F 0";;
	3) echo "3 of 4: -F 3, and up to one picture in 3 left out"; F="-F 3";;
	2) echo "4 of 4: -F 2, up to every other one"; F="-F 2";;
	esac
	sleep 3
	TYR_REAL=1 TYR_TIMES=1 TYR_DEMO=2 /root/tyrian -x -j $F -t /root/levels > /root/show.txt 2>&1
	grep 'of play' /root/show.txt
	echo "=== skip $n" >> $OUT
	cat /root/show.txt /root/tyr_frames.txt /root/tyr_card.txt >> $OUT
done
sync
if [ $# -ge 1 ]; then
	echo "sending $OUT to $1"
	nc $1 ${PORT-9000} < $OUT && echo "done"
fi
