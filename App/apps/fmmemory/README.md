# FM Memory

This is the memory-mode half of GOGUFW Broadcast FM. It must be installed
together with `FMVFO.app`; use V/M, F+3 or long 3 to switch modes. BAND, F+1 and long 1 cycle bands. Memory skips bands without saved stations.

The implementation is shared with `../fmvfo/fmvfo_app.c` and built with
`FM_MEMORY_ONLY` so both apps keep identical controls and visuals without
duplicating two independent source implementations.
