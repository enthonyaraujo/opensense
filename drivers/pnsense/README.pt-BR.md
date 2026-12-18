# PNSense Driver

[English](README.md) · **Português (Brasil)**

O código do módulo fica em `src/pnsense.c`. A base original é o [Linuwu-Sense no commit 4483b6c](https://github.com/0x7375646F/Linuwu-Sense/tree/4483b6c38b9bb963ac9ada9ca476578e0c63cc08). Os créditos e avisos de licença dos autores originais permanecem no código. A licença original está em [LICENSE](LICENSE).

Enthony Araujo incorporou melhorias nos comandos e na telemetria das ventoinhas e adotou a identidade PNSense Driver. As alterações estão identificadas no código C. Consulte o [guia das ventoinhas](../../docs/fan-protocol.pt-BR.md) para entender o comportamento e os testes.

Faça alterações diretamente em `src/pnsense.c`. O Meson empacota o código e o Makefile para o DKMS, que compila `pnsense.ko` com o nome de registro `pnsense-driver`.
