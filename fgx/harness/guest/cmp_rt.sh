chmod 755 /root/tyrian
cd /root/tyrian21
for d in 1 2 3 4 5; do
  TYR_STATE=/root/st$d.txt TYR_DEMO=$d /root/tyrian -s -j -x > /root/out$d.txt 2>&1
  echo "demo $d rc $?" >> /root/rc.txt
  mv /root/tyr_frames.txt /root/fr$d.txt
  mv /root/tyr_card.txt /root/cd$d.txt
  sync
done
