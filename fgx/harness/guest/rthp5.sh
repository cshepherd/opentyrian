chmod 755 /root/tyrian
cd /root/tyrian21
TYR_PROF=1 TYR_DEMO=5 /root/tyrian -s -j -x > /root/out.txt 2>&1
sync
