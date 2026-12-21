chmod 755 /root/tyrian
cd /root/tyrian21
for d in 2 4 3; do
  TYR_DEMO=$d /root/tyrian -s -j -x > /root/out$d.txt 2>&1
  echo "demo $d rc $?" >> /root/rc.txt
  mv /root/tyr_frames.txt /root/fr$d.txt
  mv /root/tyr_sect.txt /root/sc$d.txt
  sync
done
