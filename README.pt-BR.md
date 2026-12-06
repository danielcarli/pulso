# pulso

![pulso](docs/screenshot.png)

Monitor de temperatura, processador, memória e rede para o [Omarchy](https://omarchy.org),
com um ícone na barra (termômetro + velocímetro, ao lado da bateria) e um **limite de
temperatura da CPU** que você liga pela janela.

[English](README.md)

- **Temperatura**: sensores do pacote e de cada núcleo, ventoinhas, gráfico do último minuto
- **Processador**: uso total e por núcleo, carga média
- **Memória**: em uso, cache, swap
- **Rede**: download e upload por segundo e totais (túneis de VPN e pontes de containers não contam em dobro)
- **Processos**: os 8 programas que mais usam CPU e os 8 que mais usam memória, agrupados por nome; clique direito para encerrar
- Segue o tema, os cantos das janelas e o idioma do Omarchy (English, Português, Español, Français, Deutsch, Italiano, 日本語)

Feito em C++20 e Qt Quick. Lê `/proc` e `/sys` direto, sem rodar outros programas; o
processo da barra (`pulso stream`) quase não usa CPU.

## Instalar

Pelo AUR:

```sh
yay -S pulso
```

Pelo código-fonte:

```sh
git clone https://github.com/danielcarli/pulso
cd pulso
bin/install
```

Só isso: o ícone aparece na barra de todos que estiverem logados, e a cada login depois.
Clique esquerdo abre o pulso, clique direito mostra/esconde a temperatura. Se você tirar o
ícone da barra, ele não volta sozinho; `pulso install-bar --force` coloca de novo.

## Limite de temperatura

Ligue na janela, escolha um limite entre 50 e 100 °C, e o serviço `pulso-guard` mantém a
CPU abaixo dele:

- A cada segundo ele lê a temperatura. Acima do limite, abaixa a frequência máxima que a
  CPU pode usar (`scaling_max_freq` do `cpufreq`), mais forte quanto mais acima estiver;
  4 °C abaixo do limite, devolve a velocidade aos poucos.
- O teto é uma porcentagem da velocidade máxima de cada núcleo, então CPUs híbridas
  (núcleos P e E da Intel) desaceleram por igual.
- Intel mais antigos, sem HWP (antes da 6ª geração), arredondam qualquer teto entre a
  frequência base e o turbo para o turbo máximo. O pulso lê o teto de volta e desce
  abaixo dessa faixa; nessas máquinas o limite funciona da frequência base para baixo.
- O thermald também usa esse teto e devolve o máximo quando termina; enquanto limita, o
  pulso confere quatro vezes por segundo e baixa de novo.
- Nunca sobe um teto definido por outro: se o TLP, o auto-cpufreq ou você limitaram a CPU,
  "velocidade máxima" é esse limite.
- Desligar o limite, parar o serviço ou desinstalar devolve todos os tetos. Se o serviço
  cair enquanto segura a CPU, ele devolve os tetos quando voltar.
- O serviço só roda enquanto o limite está ligado. Máquinas sem `cpufreq` (a maioria das
  máquinas virtuais) não podem ser limitadas; a janela avisa.

**Permissões.** A janela muda o limite com `pkexec pulso guard-set on|off <°C>`. A regra
polkit deixa quem está sentado na máquina (sessão local ativa) fazer isso sem senha,
porque tudo o que dá para fazer é ligar/desligar e escolher entre 50 e 100 °C. Sessões
remotas ou inativas pedem administrador. Para sempre pedir senha, sobrescreva
`org.omarchy.pulso.guard-set` em `/etc/polkit-1/rules.d/`.

## Atalhos

| Tecla | Ação |
|---|---|
| `G` | Liga/desliga o limite |
| `+` / `-` | Sobe/desce o limite |
| `Enter` | Aplica o novo limite |
| Clique direito / `Del` | Encerra um processo |
| `?` | Mostra os atalhos |
| `Q` | Sair |

## Licença

GPL-3.0 ou posterior. As fontes incluídas são SIL Open Font License; veja `NOTICE.md`.
