# Open Multilingual Wordnet lexical data

Public source: [omwn/omw-data, revision 406bf83b3c507a3d1f26e88252d5d66893fd36bf](https://github.com/omwn/omw-data/tree/406bf83b3c507a3d1f26e88252d5d66893fd36bf). These lexical maps are independent of evaluation datasets. Original licenses and attributions govern each derived binary; the Apache-2.0 source code license does not replace them. The Wiktionary-derived maps use CC BY-SA 3.0.

Changes: map source lemmas to existing WordNet 3.0 concept IDs, replace underscores with spaces, Unicode case-fold, remove duplicate pairs, sort and front-code. No source sentence generation or statistical model.

## Rebuild (C17)

From c-beta, build the existing libraries with `make WEB=0 build/libminidora-chat.a build/libminidora-decision.a`, then:

```sh
cc -std=c17 -Iinclude -Isrc tools/multilingual_lexicon_compile.c build/libminidora-chat.a build/libminidora-decision.a -lm -o multilingual-compile
./multilingual-compile data/vocabulary.tsv SOURCE_TAB data/lexicon-LANG.bin
```

## fra

WOLF — Benoît Sagot and Darja Fišer (2008), Building a free French wordnet from multilingual resources.

License: CeCILL-C; [original license notice](multilingual-licenses/fra-LICENSE.txt).

Source: [wns/fra/wn-data-fra.tab](https://github.com/omwn/omw-data/blob/406bf83b3c507a3d1f26e88252d5d66893fd36bf/wns/fra/wn-data-fra.tab)

- Source SHA-256: `6effab15723bbb482f2922d42eb1db37c8586984ce7735ebfe0a096000b69f86`
- Output `lexicon-fra.bin` SHA-256: `6794bc027dad795bee6210570ae9da42306b66e31ad9b3e28b3c0a49617ba98d`

## ita

MultiWordNet — Emanuele Pianta, Luisa Bentivogli and Christian Girardi (2002), MultiWordNet: Developing an Aligned Multilingual Database.

License: CC BY 3.0; [original license notice](multilingual-licenses/ita-LICENSE.txt).

Source: [wns/ita/wn-data-ita.tab](https://github.com/omwn/omw-data/blob/406bf83b3c507a3d1f26e88252d5d66893fd36bf/wns/ita/wn-data-ita.tab)

- Source SHA-256: `251ac0097ef81a7ed0d283f6852953106a37dbb8c1b9f93d87079641c271eafa`
- Output `lexicon-ita.bin` SHA-256: `ac1d03ce6026ef172b2fa6b9a7a0e3b6b854f99d4f796c847ba800b3199319da`

## por

OpenWN-PT — Valeria de Paiva and Alexandre Rademaker (2012), Revisiting a Brazilian WordNet.

License: CC BY-SA 3.0; [original license notice](multilingual-licenses/por-LICENSE.txt).

Source: [wns/por/wn-data-por.tab](https://github.com/omwn/omw-data/blob/406bf83b3c507a3d1f26e88252d5d66893fd36bf/wns/por/wn-data-por.tab)

- Source SHA-256: `0ba180e2d2a5317e61b4ebe94a7e969e68eea2d9e60705e1e9053c6e2ac5e684`
- Output `lexicon-por.bin` SHA-256: `097d1ad32635d758fff121151fae421c126c684addf35e5f7c901f48f24d5f19`

## spa

Multilingual Central Repository — Aitor Gonzalez-Agirre, Egoitz Laparra and German Rigau (2012), Multilingual Central Repository version 3.0.

License: CC BY 3.0; [original license notice](multilingual-licenses/mcr-LICENSE.txt).

Source: [wns/mcr/wn-data-spa.tab](https://github.com/omwn/omw-data/blob/406bf83b3c507a3d1f26e88252d5d66893fd36bf/wns/mcr/wn-data-spa.tab)

- Source SHA-256: `0ec37ce94ee2acc63ad6b120e1051f9841d172778cc24adc0023fb8dccf0a7cd`
- Output `lexicon-spa.bin` SHA-256: `ccd102b26692e64cbef9ab3ffbd51077bfc0664f74e84713930a29fd445a602f`

## rus

Wiktionary contributors; compilation by Francis Bond and Ryan Foster (2013), Linking and Extending an Open Multilingual Wordnet.

License: CC BY-SA 3.0; [original license notice](multilingual-licenses/wikt-LICENSE.txt).

Source: [wns/wikt/wn-wikt-rus.tab](https://github.com/omwn/omw-data/blob/406bf83b3c507a3d1f26e88252d5d66893fd36bf/wns/wikt/wn-wikt-rus.tab)

- Source SHA-256: `bdb2f68c2ba46ca89e131b6b3c5bd14fdbb2c2f00a9dc7cb1dd24e00f08c6751`
- Output `lexicon-rus.bin` SHA-256: `73156d1e2890301b91be381bf275cc47e6e2bab69accf4222bc8c62056492808`

## hin

Wiktionary contributors; compilation by Francis Bond and Ryan Foster (2013), Linking and Extending an Open Multilingual Wordnet.

License: CC BY-SA 3.0; [original license notice](multilingual-licenses/wikt-LICENSE.txt).

Source: [wns/wikt/wn-wikt-hin.tab](https://github.com/omwn/omw-data/blob/406bf83b3c507a3d1f26e88252d5d66893fd36bf/wns/wikt/wn-wikt-hin.tab)

- Source SHA-256: `7155e245d475c26eab4c551ccd94a6d0a9fbbf007012401a921d34005c8983d2`
- Output `lexicon-hin.bin` SHA-256: `590218072584cef0e043e93a5f802299d9554b2f10e6266cf35c90f3f03118db`

## cmn

Wiktionary contributors; compilation by Francis Bond and Ryan Foster (2013), Linking and Extending an Open Multilingual Wordnet.

License: CC BY-SA 3.0; [original license notice](multilingual-licenses/wikt-LICENSE.txt).

Source: [wns/wikt/wn-wikt-cmn.tab](https://github.com/omwn/omw-data/blob/406bf83b3c507a3d1f26e88252d5d66893fd36bf/wns/wikt/wn-wikt-cmn.tab)

- Source SHA-256: `a850d11dd39d24a972797fcbdedecd737485b74d8b4e0665008a80916520f6d0`
- Output `lexicon-cmn.bin` SHA-256: `917e6211f59e55fd387c6341df521bca2e199cf09471d34be3f10d3d4e4979be`
