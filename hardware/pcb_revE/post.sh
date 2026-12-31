#!/bin/bash
set -e
O=out_$BOARD
/usr/bin/python3 post.py; cp $O/rules.kicad_pro.keep $O/emobox.kicad_pro
/usr/bin/python3 -c "import pcbnew; b=pcbnew.LoadBoard('$O/emobox.kicad_pcb'); pcbnew.ZONE_FILLER(b).Fill(b.Zones()); pcbnew.SaveBoard('$O/emobox.kicad_pcb',b)"; cp $O/rules.kicad_pro.keep $O/emobox.kicad_pro
/usr/bin/python3 gnd_vias.py | tail -1; cp $O/rules.kicad_pro.keep $O/emobox.kicad_pro
/usr/bin/python3 drc.py $O/emobox.kicad_pcb /tmp/${BOARD}.rpt
