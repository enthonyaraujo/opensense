# PNSense Driver

**English** · [Português (Brasil)](README.pt-BR.md)

The kernel module source is in `src/pnsense.c`. The original base is
[Linuwu-Sense at commit 4483b6c](https://github.com/0x7375646F/Linuwu-Sense/tree/4483b6c38b9bb963ac9ada9ca476578e0c63cc08).
The original authors and licensing notices are retained in the source, and
the upstream license is included in [LICENSE](LICENSE).

The imported source incorporates the fan command and telemetry improvements
and the PNSense Driver identity by Enthony Araujo. The changes are marked
in the C source. See [fan controls and telemetry](../../docs/fan-protocol.md)
for behavior and tests.

Make future driver changes directly in `src/pnsense.c`. Meson packages
the source and Makefile for DKMS, which builds `pnsense.ko` under
the DKMS name `pnsense-driver`.
