# sh /root/play MAC-ADDRESS [TYRIAN'S OPTIONS]: a game as anybody plays it, how many
# frames a second it had, and each one's time sent to that machine, where
# something has to listen on port 9000 (or $PORT) and to hang up when no more comes
if [ $# -lt 1 ]; then
	echo "usage: sh /root/play MAC-ADDRESS [-S SLOT]"
	exit 1
fi
MAC=$1
shift
OUT=/root/play.txt
cd /root/tyrian21
TYR_TIMES=1 /root/tyrian -x $* > /root/show.txt 2>&1
grep 'of play' /root/show.txt
grep 'keyboard' /root/show.txt
cat /etc/build > $OUT
df / >> $OUT
echo "=== play" >> $OUT
cat /root/show.txt /root/tyr_frames.txt /root/tyr_card.txt >> $OUT
echo "sending $OUT to $MAC"
nc $MAC ${PORT-9000} < $OUT && echo "done"
