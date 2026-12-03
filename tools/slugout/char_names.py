"""From Slugout's char_names.py (Rakki and the Slugout team): only _records, which its level 5 / 6 menu uses."""


def _records(dol, data, ptr, n):
    if data.base <= ptr < data.here:                                                          
        return bytearray(data.blob[ptr - data.base:ptr - data.base + n])
    return bytearray(dol.read(ptr, n))
