# Controle e telemetria das ventoinhas

[English](fan-protocol.md) · **Português (Brasil)**

O [código do PNSense Driver](../drivers/pnsense/src/pnsense.c) inclui as melhorias de controle e telemetria de Enthony Araujo. Os avisos originais de direitos autorais e licença permanecem no código distribuído.

## Como interpretar as leituras

- `fan_speed` contém o último par de ajustes de CPU e GPU confirmado pelo firmware. Zero significa Auto. O par não indica a rotação física nem registra mudanças posteriores feitas pelo firmware. Antes do primeiro ajuste conhecido ou após uma atualização incompleta, a leitura retorna `ENODATA`. Selecionar um modo envia uma nova solicitação.
- O driver processa um comando por vez, verifica o byte inferior de estado em cada etapa e interrompe a sequência em caso de falha ou ausência de confirmação. Etapas anteriores podem ter surtido efeito. Não há nova tentativa nem reversão automática.
- `hwmon` fornece as rotações medidas em RPM. Os índices de CPU e GPU permanecem fixos. No mapa V4 padrão, a máscara de sensores determina quais canais opcionais ficam disponíveis para leitura. O PHN14-51 mantém as duas ventoinhas do controlador embarcado (EC).

| hwmon | Identificação | Comando de leitura V4 | Bit da máscara |
| --- | --- | --- | --- |
| fan1 | CPU | 0x0201 | 1 |
| fan2 | GPU | 0x0601 | 5 |
| fan3 | SYS2 | 0x0801 | 7 |
| fan4 | GPU2 | 0x0901 | 8 |

Ao atualizar o diagnóstico em **Settings → Driver**, o aplicativo consulta os canais opcionais. A identificação precisa corresponder e a leitura deve estar entre 0 e 15000 RPM. O painel mantém os dois controles originais. Canais ausentes não geram consultas adicionais ao firmware.

## Evidências e limites

A análise estática de 17/12/2026 usou os pacotes fornecidos para Windows x64. As observações se aplicam às versões analisadas. A compilação e os testes dispensam binários, recursos visuais e código descompilado da Acer.

| Pacote | Observação | Referência |
| --- | --- | --- |
| NitroSense 5.2.84 | O agente verifica o byte menos significativo após mudanças de modo e velocidade. Para controle manual, envia o índice do grupo e a porcentagem. | AcerAgentService.exe, 0x14003d120, REA `ev_77e93091b2c81257c4593f12a85691ba8c6f0a139cb2374331f3756984d6b7ce` |
| NitroSense 5.2.84 | CPU e SYS1 usam a mesma solicitação. SYS2 usa o sensor 8 e as GPUs usam 6 e 9. Respostas bem-sucedidas trazem a leitura de 16 bits acima do byte de estado. | REA `ev_c68d4e20e59fc5a634a155f10225d0f9d56c6b1f3e073a6283a7657a425f2fe5`, `ev_5023ba78f7f2f4bf2269d87dca91b9910270640d53b59fcdaa868a19207b675f`, `ev_14b5f44fa55ff51d59885c52987a8a01063689dfd140b4d2a693cd90b9c56d67` |
| PredatorSense 5.2.109 | O serviço de hardware retorna um resultado de 32 bits. O agente usa os mesmos padrões de leitura para os sensores 8, 6 e 9. | AcerHardwareService.exe, REA `ev_d6097a651e6af434a78f9eb020983169e791d579565ba4609f44d0cc5668d3c2`. AcerAgentService.exe, desmontagem local em 0x14003cfa9 e 0x14003cfd0 |
| Nitro Control Center 7.088 | FanSpeedSetting 7.87.0.0 inclui controles WPF para CPU, GPU e ventoinhas 3 e 4. A presença desses controles não comprova que o protocolo seja o mesmo nem que as ventoinhas estejam instaladas. | REA BAML `ev_331ac19f2852c0e753ae5aaa4729a4f8297454cc5155cdd55f7c9ffafa2954da` |

O mapeamento no Linux usa os identificadores V4 e a máscara do driver. SYS1 foi omitido para evitar duplicar a leitura da CPU. O protocolo das ventoinhas não habilita controle manual dos canais extras, curvas de ventilação ou overclock da GPU. Os [ajustes da GPU](gpu-profiles.pt-BR.md) usam um serviço separado. Ainda é preciso validar cada canal opcional em hardware compatível com o módulo carregado.

## Como testar sem instalar

Execute na raiz do repositório com sed, Meson, arquivos de desenvolvimento do GTK4 e cabeçalhos correspondentes ao kernel.

```sh
meson setup build-driver -Dpackage_driver=true -Dwerror=true --prefix=/usr
meson compile -C build-driver
meson test -C build-driver --print-errorlogs
meson install -C build-driver --destdir "$PWD/build-driver/stage"
make -C build-driver/stage/usr/src/pnsense-driver-*
```

Os testes compilam funções selecionadas do driver com transporte ACPI simulado. Verificam a ordem dos comandos, falhas em cada etapa, respostas inválidas e visibilidade dos canais. A sincronização no kernel e a resposta física da refrigeração exigem validação separada.
