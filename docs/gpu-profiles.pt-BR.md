# Ajustes da NVIDIA por perfil térmico

[English](gpu-profiles.md) · **Português (Brasil)**

A combinação verificada é o **Acer Nitro ANV15-51** com NVIDIA de ID PCI `10de:25ac` e subsistema `1025:171e` (RTX 3050 Laptop de 6 GB). Outras placas, inclusive GPUs diferentes vendidas no mesmo modelo, mantêm os perfis térmicos normais. Os ajustes ficam desativados se faltar identificação, houver vários dispositivos de vídeo NVIDIA ou o perfil de plataforma do PNSense estiver ausente.

| Nome na interface | Perfil do kernel | Comportamento adicional |
| --- | --- | --- |
| Performance | `balanced-performance` | Solicita +100 MHz na GPU quando conectado à tomada |
| Balanced | `balanced` | Desfaz os ajustes do PNSense |
| Quiet | `quiet` | Solicita WhisperMode na tomada, se disponível |
| Eco | `low-power` | Solicita WhisperMode, se disponível. Na bateria, reduz brilho e volume e desliga a iluminação do teclado compatível |

O modo térmico funciona de forma independente. Esses serviços mantêm o plano de energia do ambiente gráfico, os limites da CPU, as curvas das ventoinhas, o limite de potência da GPU e a frequência da VRAM.

## Frequência da GPU

A unidade do driver inicia `pnsense-gpu.service`. O serviço de sistema não oferece socket de comandos nem aceita frequências fornecidas pelo usuário. Ele acompanha o perfil efetivo do driver, inclusive mudanças por atalhos ou outros programas. A [API de ajuste de frequência da NVML](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html) pode exigir privilégios administrativos. Por isso, o serviço faz as alterações e a interface GTK roda como usuário comum.

A cada dois segundos, o serviço verifica a alimentação e o estado da GPU. Adia operações durante a suspensão e libera a NVML entre operações. Identifica a GPU pelo barramento PCI, verifica a faixa gráfica P0 e só aplica o ajuste a partir de zero. Preserva ajustes de outras ferramentas e confirma o valor por leitura após a escrita.

Ao sair de Performance, desconectar o carregador ou parar o serviço, ele remove apenas os +100 MHz que aplicou, desde que o valor não tenha mudado. Se a GPU estiver suspensa, a verificação ocorre ao despertar. Um arquivo privado mantém o registro do ajuste entre reinicializações automáticas do serviço. O ganho real de frequência e FPS varia.

Consulte `journalctl -b -u pnsense-gpu.service`. A ferramenta `pnsense-gpu --check` instalada em libexec lê a faixa e o ajuste atual sem alterá-los, mas pode despertar a GPU. Para manter os perfis térmicos sem overclock automático, execute `sudo systemctl mask --now pnsense-gpu.service`. Para reativar, remova a máscara com `systemctl unmask` e inicie o serviço.

## Recursos da sessão

O serviço do usuário `pnsense-power.service` só aplica estes recursos quando o perfil ativo corresponde ao plano salvo para a fonte de energia atual. Essas operações dispensam Polkit.

- O WhisperMode exige os controles nativos opcionais NVAPI JPAC da NVIDIA, uma única GPU e confirmação de suporte. Se alguma verificação falhar, o estado é preservado. O serviço não força a ventilação nem usa um limitador de quadros como substituto. Se o WhisperMode já estiver ativo, permanece assim. Uma nova solicitação usa Quiet com mínimo de 45 FPS. Se um comando posterior for rejeitado, o serviço solicita a desativação. O driver Linux 620.85.02 testado no ANV15-51 não expôs as interfaces JPAC. Esse caminho foi testado apenas com um provedor simulado.
- Na bateria, Eco limita a 40% o brilho do painel Intel e o volume da saída padrão. Solicita brilho zero em `acer::kbd_backlight`, se disponível. O brilho usa permissões da sessão logind. O áudio requer `pactl` e canais com níveis iguais. O serviço ignora dispositivos indisponíveis, preserva níveis abaixo do limite e só restaura valores que ainda correspondam ao limite aplicado. Antes de restaurar o áudio, confere o nome da saída padrão. Os valores ficam na memória enquanto o serviço de energia estiver em execução.

## Evidências de compatibilidade

O modelo e o ajuste gráfico vêm da entrada PCI correspondente no NitroSense 5.2.84 para Windows x64 e da tabela de modos do serviço de hardware. Performance seleciona Extreme. Turbo é um modo distinto do firmware. A sequência nativa do WhisperMode usa 45, embora uma mensagem de diagnóstico mencione 60. A presença da interface no Windows não garante suporte no Linux. O PNSense dispensa binários e arquivos de configuração da Acer para compilar e executar.
