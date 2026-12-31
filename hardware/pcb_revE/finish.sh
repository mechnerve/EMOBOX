#!/bin/bash
# re-run the stages after routing (keeps the project rules file)
set -e
O=out_$BOARD
cp $O/rules.kicad_pro.keep $O/emobox_placed.kicad_pro
/usr/bin/python3 build.py finish
cp $O/rules.kicad_pro.keep $O/emobox.kicad_pro
/usr/bin/python3 drc.py $O/emobox.kicad_pcb /tmp/${BOARD}.rpt
for i in 1 2 3; do /usr/bin/python3 build.py stitch /tmp/${BOARD}.rpt; cp $O/rules.kicad_pro.keep $O/emobox.kicad_pro; /usr/bin/python3 drc.py $O/emobox.kicad_pcb /tmp/${BOARD}.rpt; done
