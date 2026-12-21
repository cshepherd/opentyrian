chmod 755 /root/tyrian
cd /root/tyrian21
TYR_DEMO=1 /root/tyrian -s -j -x > /root/out1.txt 2>&1
echo "demo 1 rc $?" >> /root/rc.txt
mv /root/tyr_frames.txt /root/fr1.txt
mv /root/tyr_card.txt /root/cd1.txt
sync
