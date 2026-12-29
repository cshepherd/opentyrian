# sh /root/hitch MAC-ADDRESS [PORT]: Assassin twice, as it is and with the network
# off, and how long each tick took, sent to that machine, where something has to
# listen and to hang up when no more comes
if [ $# -lt 1 ]; then
	echo "usage: sh /root/hitch MAC-ADDRESS [PORT]"
	exit 1
fi
PORT=${2-9000}
OUT=/root/hitch.txt
cat /etc/build > $OUT
df / >> $OUT
ps -axl >> $OUT
for net in on off
do
	echo "Assassin with the network $net, about a minute"
	[ $net = off ] && ifconfig wz0 down
	TYR_DEMO=2 /root/tyrian -x -j -t /root/levels > /root/show.txt 2>&1
	echo "=== network $net" >> $OUT
	cat /root/show.txt /root/tyr_frames.txt /root/tyr_card.txt >> $OUT
done
ifconfig wz0 up
ps -axl >> $OUT
sleep 2
echo "sending $OUT to $1"
nc $1 $PORT < $OUT && echo "done"
