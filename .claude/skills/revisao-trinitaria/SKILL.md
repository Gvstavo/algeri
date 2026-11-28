---
name: revisao-trinitaria
description: Revisão de código em três perspectivas independentes (Moderado, Cirúrgico, Guardião) com síntese e veredito final. Use quando pedirem revisão trinitária, revisão completa ou /revisao-trinitaria.
---

# Revisão Trinitária

Três revisores independentes olham o mesmo código, cada um com um mandato, e você (o fio principal) faz a síntese e dá o veredito.

| Subagente | Mandato |
|---|---|
| `revisor-moderado` | O código é suficiente para seguir em frente? Veredito PASSA / NÃO PASSA. |
| `revisor-cirurgico` | Qualidade técnica: legibilidade, estrutura, eficiência, erros, testabilidade, convenções. Não trata de segurança. |
| `revisor-guardiao` | Defesa: entrada, injeção, autorização, segredos, corridas, limites. Exige cenário concreto. |

Os três só têm ferramentas de leitura (Read, Grep, Glob). **Você não edita código durante a revisão.**

## Passo 1 — Escopo

1. **Se o usuário passou caminhos** (arquivos ou pastas), o escopo são esses caminhos.
2. **Se nada foi passado**, o escopo é o diff do branch atual:
   - Descubra a base: o branch principal do repositório (`git symbolic-ref refs/remotes/origin/HEAD` ou, na falta de remoto, `master`/`main`, o que existir). Se o branch atual for a própria base, use só as mudanças não commitadas.
   - Gere o diff com `git diff <base>...HEAD` **mais** as mudanças não commitadas (`git diff HEAD`, que cobre o que está em stage e fora dele). Inclua arquivos novos não rastreados que forem relevantes (`git ls-files --others --exclude-standard`), listando-os pelo caminho.
   - Como os subagentes não têm Bash, salve tudo em `.claude/tmp/revisao-diff.patch` (crie a pasta se preciso) e passe esse caminho para eles.
   - Se o diff estiver vazio, avise o usuário e pare.
3. **Anote o contexto:** linguagem, propósito do código, como ele roda (binário, servidor, biblioteca, teste, script), e as regras relevantes do `CLAUDE.md` do projeto. Se o propósito não estiver claro pelo código, pela mensagem dos commits ou pelo pedido, **pergunte ao usuário uma única vez** antes de disparar os revisores.

## Passo 2 — Disparo paralelo

Chame `revisor-moderado`, `revisor-cirurgico` e `revisor-guardiao` **na mesma mensagem**, com três chamadas da ferramenta Agent, para que rodem em paralelo e nenhum veja o resultado do outro.

Cada prompt precisa ser **autossuficiente** (o subagente não vê esta conversa) e conter:

- o escopo: os caminhos a revisar ou o caminho `.claude/tmp/revisao-diff.patch`, e que ele pode ler os arquivos completos do repositório para entender o contexto;
- o contexto: linguagem, propósito, como o código roda, regras do projeto que importam;
- o lembrete: "Fique no seu mandato e responda exatamente no FORMATO DE SAÍDA COMUM, com arquivo:linha em cada achado."

Não passe para um revisor nada do que os outros disseram.

## Passo 3 — Síntese (feita por você)

1. **Verifique cada achado CRÍTICO ou ALTO no código** (leia o trecho apontado e o necessário ao redor) antes de aceitá-lo. Descarte o que não se confirmar e diga que descartou, com o motivo em uma linha.
2. **Deduplique:** quando o mesmo problema vem de mais de um revisor, vira um achado só, anotando quem apontou. Convergência aumenta a confiança; mencione-a.
3. **Resolva conflitos com regras fixas:**
   - um achado de segurança CRÍTICO ou ALTO do Guardião prevalece sobre o PASSA do Moderado;
   - uma refatoração do Cirúrgico que o Moderado considera desnecessária entra como recomendação, não como bloqueio;
   - se uma correção do Cirúrgico enfraquece uma defesa apontada pelo Guardião, vale a do Guardião.
4. **Veredito:**
   - ✅ **APROVADO**: Moderado PASSA e não há achado confirmado ALTO ou CRÍTICO.
   - ⚠️ **APROVADO COM RESSALVAS**: Moderado PASSA e há achados ALTOS que não são de segurança.
   - ❌ **REPROVADO**: Moderado NÃO PASSA, ou há algum achado CRÍTICO confirmado, ou um ALTO de segurança.

## Passo 4 — Formato final

```
## Veredito: <emoji> <rótulo>
<1–2 frases explicando o porquê>

### Placar
| Revisor | Parecer | Críticos | Altos |
|---|---|---|---|
| Moderado | ... | n | n |
| Cirúrgico | ... | n | n |
| Guardião | ... | n | n |

### Corrigir antes do merge
(CRÍTICOS e ALTOS confirmados, por severidade: arquivo:linha, quem apontou, correção)

### Recomendado
(MÉDIOS agrupados por tema)

### Conflitos resolvidos
(omitir se não houver)
```

- No placar, conte os achados **confirmados** de cada revisor (após a verificação).
- Os achados BAIXOS ficam numa única linha final resumida.
- Liste numa linha os achados descartados na verificação, se houver.

## Encerramento

- **Não edite o código**, a menos que o usuário peça depois da síntese.
- Ao terminar, apague `.claude/tmp/revisao-diff.patch` (se foi criado).
