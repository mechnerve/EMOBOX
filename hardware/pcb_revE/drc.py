#!/usr/bin/python3
import pcbnew, sys, re, collections
pcb = sys.argv[1]; rpt = sys.argv[2]
b = pcbnew.LoadBoard(pcb)
pcbnew.WriteDRCReport(b, rpt, pcbnew.EDA_UNITS_MILLIMETRES, True)
txt = open(rpt).read()
kinds = collections.Counter(re.findall(r'^\[(\w+)\]', txt, re.M))
print(dict(kinds))
m = re.search(r'\*\* Found (\d+) unconnected', txt); print('unconnected:', m.group(1) if m else '?')
