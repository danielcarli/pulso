# Por fazer

## Publicar o pulso no AUR

A receita está pronta e testada (`aur/PKGBUILD`, `aur/pulso.install`, `aur/.SRCINFO`,
apontando para a release v0.2.0 no GitHub). O nome `pulso` estava livre no AUR em
6 dez 2026. Falta só a conta:

- [ ] Criar a conta em https://aur.archlinux.org/register
  - O AUR suspendeu novos cadastros em junho de 2026, depois de uma onda de pacotes
    maliciosos; um aviso de 13 jul 2026 na lista aur-general diz que reabriu, com
    verificação de e-mail obrigatória (link válido por 24 h) e sem e-mails descartáveis.
  - Se a página disser que o cadastro está fechado, acompanhar a lista
    https://lists.archlinux.org/archives/list/aur-general@lists.archlinux.org/
- [ ] Gerar uma chave SSH só para o AUR:
      `ssh-keygen -t ed25519 -f ~/.ssh/aur -N ""`
- [ ] Colar o conteúdo de `~/.ssh/aur.pub` em "My Account → SSH Public Key" no AUR
- [ ] Dizer ao SSH para usar essa chave com o AUR, em `~/.ssh/config`:

      Host aur.archlinux.org
        User aur
        IdentityFile ~/.ssh/aur

- [ ] Publicar: `bin/publish-aur`
- [ ] Conferir em https://aur.archlinux.org/packages/pulso e testar `yay -S pulso`

## A cada nova versão

1. Subir `pkgver` em `aur/PKGBUILD`, `pkgbuild/PKGBUILD`, `src/main.cpp` e
   `bar-plugin/manifest.json`
2. `git tag -a vX.Y.Z -m "pulso X.Y.Z" && git push origin vX.Y.Z` e criar a release no GitHub
3. Atualizar `sha256sums` em `aur/PKGBUILD` (`updpkgsums` dentro de `aur/`)
4. `bin/publish-aur`
