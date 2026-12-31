#!/bin/bash
# usage: BOARD=power_board ./route.sh   (place -> route -> finish -> DRC -> stitch)
set -e
O=out_$BOARD
/usr/bin/python3 build.py place
cp $O/emobox.kicad_pcb $O/emobox_placed.kicad_pcb; cp $O/emobox.kicad_pro $O/emobox_placed.kicad_pro; /usr/bin/python3 build.py pro; cp $O/emobox.kicad_pro $O/rules.kicad_pro.keep
/usr/bin/python3 build.py dsn
( cd $O && rm -f emobox.ses && timeout 1500 xvfb-run -a java -jar ../tools/freerouting.jar -de emobox.dsn -do emobox.ses -mp ${MP:-100} -mt 1 -da > fr.log 2>&1 ) || true
ls -la $O/emobox.ses
./finish.sh; exit 0
/usr/bin/python3 drc.py $O/emobox.kicad_pcb /tmp/${BOARD}.rpt
for i in 1 2 3; do /usr/bin/python3 build.py stitch /tmp/${BOARD}.rpt; /usr/bin/python3 drc.py $O/emobox.kicad_pcb /tmp/${BOARD}.rpt; done
