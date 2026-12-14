from perf import compare, estimated_us, PORTS


def snapshot(t, boot=1):
    result = []
    for s in "AB":
        result.extend([f"HXGW SLOT {s} generation=1 active=1",
                       f"HXGW PERF {s} boot={boot} us={t*1000000} blocks={10*t} size=520 bins={t},0,0,0,0,0,0,{t}"])
    for p in PORTS:
        result.extend([f"HXGW PORT {p} rx={20*t} tx=0 rx_lost=0 tx_lost=0", f"HXGW FILTER {p} filtered={10*t}"])
    return result


a, b = snapshot(1), snapshot(2)
r = compare(a,b)
assert r["A"]["spi_bps"]==41600 and r["B"]["route_us_upper"]=={50:500,95:">32000",99:">32000"}
assert r["A.HS1"]["filtered_per_rx"]==.5 and r["B.FT"]["rx_fps"]==20
assert estimated_us(dict(fd=False, extended=False, length=8,rtr=False),500000,0)==222
for invalid in (a,b+b,snapshot(2,2)):
    try:
        compare(a,invalid)
        raise AssertionError()
    except ValueError:
        pass
