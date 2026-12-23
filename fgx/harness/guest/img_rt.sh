chmod 755 /root/tyrian
cd /root/tyrian21
TYR_DEMO=1 /root/tyrian -s -j -x > /root/tyr_out.txt 2>&1
echo "rc $?" >> /root/tyr_out.txt
sync
