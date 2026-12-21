chmod 755 /root/tyrian
cd /root/tyrian21
TYR_DEMO=2 /root/tyrian -s -j -x > /root/out2.txt 2>&1
echo "demo 2 rc $?" >> /root/rc.txt
mv /root/tyr_frames.txt /root/fr2.txt
mv /root/tyr_card.txt /root/cd2.txt
sync
