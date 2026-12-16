# MINIDORA C17

自然文の条件式を、登録指示がなくても通常入力として受け付け、共通JSONL要求から既存の判断コアの条件評価器へ接続。対応する日英の整数・有限十進・正規化有理数・単位付き数値の等値／大小比較、存在・論理式を同じ構文木と4値評価で扱う。数値比較は既存の厳密有理数処理と単位換算を共有し、浮動小数へ変換しない。異なる単位は既存知識で換算できる場合に比較し、それ以外は未知を保つ。根拠参照は存在と整数値解決を分け、整数以外の値を持つ参照も存在条件に使い、未解決参照は未知を保つ。評価状態は出力層で表す。条件登録の経路は維持。製品機能実行、機能試験、QC、QAはNOT_RUN。C50、C60、C70はOPEN。

Ordinary condition expressions can now be submitted without registration wording. Supported Japanese and English integer, finite-decimal, normalized-rational, and unit-bearing comparisons, existence, and logical forms use the existing bounded tree and common JSONL request to reach the single core evaluator. Numeric comparison reuses exact rational arithmetic and the existing unit converter without floating-point conversion. Different units compare only when the knowledge pack provides a conversion, otherwise the result remains unknown. Evidence presence is independent of integer-value resolution, so a present non-integer evidence value can satisfy existence while an unresolved reference remains unknown. The output layer preserves its truth state. Condition registration remains on its existing path. The standard Windows MSVC C17 construction build is required; product execution, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50の通常翻訳談話では、文が変わっても主語・対象・相手の役割証拠を共通履歴に保持する。既存の動詞役割制約と一意性判定でのみ省略箇所を結び、主題としての主語優先は直前文に限定する。この処理は既存のcross-sentence capabilityで版制御し、別解析器や文面別経路を設けない。製品機能実行、機能試験、QC、QAはNOT_RUN。C50、C60、C70はOPEN。

Ordinary C50 translation discourse now retains subject, object, and recipient role evidence across sentences in the shared history. The existing verb-role constraints and unique-assignment rule still govern omitted-role binding, while subject-topic salience remains local to the preceding sentence. The existing cross-sentence capability gates this behavior by input version. No alternate parser or phrase-specific route is added. Product execution, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

翻訳時に文型は解析できても名詞の意味役割を確定できない場合、原語を未解決語として既存の部分変換へ渡す。意味型を採用せず、その語を談話根拠にも登録しない。解決できる文構造と未解決語を同じ成果に保持する。製品機能実行、機能試験、QC、QAはNOT_RUN。C50、C60、C70はOPEN。

When translation can parse a clause but cannot establish a noun's semantic role, it now passes the source term through the existing partial-transformation contract. It adopts no semantic type and does not add the term to discourse evidence. Resolvable structure and unresolved terms remain in the same result. Product execution, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Saved-dialogue condition matching now resolves the English `exist` projection against the canonical predicate identifier shared with Japanese `居る`. The existing typed condition matcher handles both projections without another parser or phrase-specific branch. The shared verb inventory also retains the prior Japanese mapping 改まる alongside 変わる and 変える for the predicate change after projection regeneration. General numeric/equality comparisons, broader existence-operator coverage, and free date ranges remain open. The Windows MSVC C17 construction build exited 0. Product execution, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Saved-dialogue temporal matching now parses explicit year-month-day dates through the shared notice-time parser. The same date is compared across factual event spans and temporal follow-up conditions, gated by the existing temporal-evidence capability. Relative dates without a fixed anchor and date ranges remain unresolved. The Windows MSVC C17 construction build exited 0. Product execution, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Saved-dialogue matching now carries the parsed relation for factual subordinate clauses into the same bounded condition-scope matcher used by follow-up questions. It keeps `if` contexts and also connects established factual `because`, `when`, `before`, `after`, and `while` relations through their existing relation IDs; non-factual clauses are not promoted. This remains a C50 construction unit, not full condition or conversation closure. The Windows MSVC C17 construction build exited 0. Product execution, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Nested C50 conditional scopes now flow through the typed JSONL meaning and core validation into saved-dialogue matching. Same-relation nested scopes use bounded conjunctive matching, while distinct relations remain separate. A single condition retains its existing JSONL object shape. The standard Windows MSVC C17 construction build exited 0. Product execution, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Saved-dialogue condition matching now treats bounded same-operator AND/OR groups as associative and order-independent. One bounded matcher compares the contained semantic clauses while retaining precedence across mixed operators, polarity, typed roles, and the existing 15-node limit. No alternate condition parser or phrase-specific route was added. The standard Windows MSVC C17 construction build exited 0. Functional execution, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Typed questions now carry bounded conjunction and disjunction trees from the existing clause parser through one JSONL meaning into core validation and saved-dialogue matching. The core checks each operator, predicate, polarity, typed role, and source span before the contextual selector compares the same condition structure against a candidate. The existing single-atom JSONL shape remains accepted. Outer relation types beyond the supported conditional path, general equality/comparison/existence operators, and free date ranges remain unsupported. The standard Windows MSVC C17 construction build exited 0. Product execution, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Natural topic-source acquisition now returns unsuccessful catalog or article attempts to the same core evaluation. The result is linked to the acquisition judgment, and only a usable body can become cited evidence. The standard Windows MSVC C17 construction build exited 0. Functional execution, QC, and QA remain NOT_RUN. C60 and its dependent stages remain OPEN.

Typed polar questions in C50.r98 and C70.r229 now pass their predicate and explicit semantic roles to the shared saved-dialogue selector. Matching activity and observation records can reach the common contextual answer path. The standard Windows MSVC C17 construction build exited 0. Runtime observation, QC, and QA remain NOT_RUN. This does not close condition-bearing knowledge questions or either stage. C50, C60, and C70 remain OPEN.

The shared C50.r97 and C70.r228 translation path binds the complete source after an explicit colon before splitting chat actions. This prevents a verb inside the source from becoming a separate request. English present/past homographs remain ambiguous through discourse resolution and render both Japanese forms with `／`; the core does not treat the selected tense as a definite event. Direct input-to-core observations returned `CHAT_LANGUAGE_READY` for “The dog runs,” “I read a book,” and “I write a letter.” The shared noun lexicon now includes `library`/`libraries` as a location or organization. The explicit request `Translate into Japanese: The library opens.` returns `図書館は開く。` with `CHAT_LANGUAGE_READY`. The Windows MSVC C17 construction build exited 0. C50, C60, and C70 remain OPEN.

The endpoint trace exposed a shared input defect: same-scope candidates were kept ambiguous before checking whether one interpretation bound more of the explicit source text or carried typed meaning evidence. The common selector now uses those signals and preserves ties when the evidence is equal. Explicit free-text translation with a colon-delimited body binds the whole source before sentence partitioning, and the core accepts the shared unresolved-meaning record for clarification. The Windows MSVC C17 build exited 0. Ordinary C70 CLI observations include `Hello.` receiving a greeting and a two-sentence Japanese translation carrying the omitted subject into `I write the letter.` The C50 input/core profile produced the same two-sentence translation through its common path. A sentence with an unsupported proper name remains unresolved. These were focused construction-path observations, not broad QC or QA. C50, C60, and C70 remain OPEN.

Competing natural-input candidates that cover the same exact source range now return distinct meanings through the shared ambiguity contract, regardless of how a parser segments or scores them. This keeps the normal C17 entry point on one common selection path. The standard Windows MSVC C17 construction build exited 0 and generated `minidora.exe` and `minidora.lib`; functional execution, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

When tied interpretations share independent leading or trailing clauses, the input boundary sends those clauses through the ordinary compound evaluator and keeps each nonempty differing middle as an unresolved meaning, including multiple clauses. Factoring is withheld when a moved clause depends on a same-turn part or a preceding clause, preserving the whole-interpretation path for dependent alternatives. The standard Windows MSVC C17 construction build exited 0; functional execution, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Session orchestration now consumes named capabilities from the shared input profile for effects, web access, speech, compound results, and dependency replay. Historical grammar versions remain at the input boundary; the session layer no longer interprets their revision numbers. Structured-proof display requests use the shared renderer's finite report budget instead of a separate 24,000-character ceiling. The serialized report remains bounded by `MD_STRUCTURED_REPORT_LIMIT`, and rendered output remains bounded by the renderer allocation. The Windows MSVC C17 construction build exited 0 and produced `minidora.lib` and `minidora.exe`. CLI display, functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Free-text translation activation is now represented once in the shared surface input profile for C50.r42 and C70.r114, and the ordinary parser consumes that capability at each translation entry. The translator and cross-sentence role resolver remain the common downstream path. The Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

An ordinary request that follows a generic unresolved-intent clarification now records that question as answered at the shared judgment-save boundary, including direct and nested evaluation paths. This closes the state link only; C50, C60, and C70 remain OPEN. The standard Windows MSVC C17 construction build is required; functional checks, QC, and QA remain NOT_RUN.

Free-text science questions use the shared direct-question grammar, bind typed JSON input, and enter the same registered specialized-capability selector and evaluator as structured requests; the original utterance remains the evidence source, and the requested result item is preserved. This connects the ordinary entrance to the shared C70 execution contract but does not close domain-model coverage. Natural-language and structured JSONL requests also share C60's bounded evidence-acquisition path, and follow-up processing preserves the original input mode after retrieval. Current C50.r96 routes explicit direct role questions through the shared typed meaning path, checks saved dialogue first, then uses bounded article evidence and returns the matched source sentence; prior C50 grammar revisions retain their recorded route. C70.r226 serializes role-based follow-ups through the shared typed meaning, including an omitted predicate inherited from prior dialogue. C70.r227 enables the same typed-question source path for the default input profile while preserving prior C70 wire behavior. The core resolves inherited predicates against the newest compatible saved dialogue frame and reuses the contextual answer path. The standard Windows MSVC C17 construction build exited 0 and produced `minidora.lib` and `minidora.exe`. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r93 joins C50 pronoun references to the same versioned session/core discourse binder used by C70.r7+. The shared input profile controls both reference resolution and unresolved-reference handling; prior grammar versions retain their recorded behavior. C50.r92 and C70.r224 route bilingual contextual questions through the same structural candidate arbitration and judgment operation. Dialogue events select one response focus from the typed verb roles using a shared semantic relevance order; equally relevant conflicting roles remain unresolved. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

The shared input profile now carries the bilingual verb-action capability into English and Japanese parsing, including the C50.r85+ and C70.r99+ する gloss boundary. Ambiguous meanings remain unresolved; no grammar-version check is repeated inside the action resolver. The standard Windows MSVC C17 construction build exited 0 after correcting the two legacy tokenizer call sites found by that build. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

The shared verb-frame resolver now uses the specificity of typed subject, object, and recipient evidence to break otherwise-equal contextual candidates. Missing or tied evidence remains unresolved. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

The C50 dialogue JSONL boundary now accepts only semantic role names from the language layer's canonical enum, keeping emitted and consumed role vocabulary aligned. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Shared language events now carry each parsed participant's complete source span, preserving modifiers and linked nominals for downstream roles; observation subjects use the same span contract. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.
C50.r41+ and C70.r80+ now use one input-profile capability for contextual dialogue answers. The natural-language parser and judgment core share the same existing version thresholds through the semantic profile. The standard Windows MSVC C17 construction build is required; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.
C50.r68 now routes contextual answers through the shared prior-source dependency path using an input-profile capability, matching its source-taking follow-up contract without relying on C70 revision numbers. C70.r167 retains its recorded behavior. The standard Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.
C50.r90 and C70.r84+ now use the shared profile capability for audience, purpose, and deadline edits of prior drafts. C50.r90 and C70.r70+ route role-based rewrites through the same versioned chat edit path; earlier profiles retain their recorded behavior. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50 current topic lookup and C70.r166+ now share a profile capability for answering reason and mechanism questions from acquired article text, using the existing contextual answer resolver. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Structured JSONL and natural requests with source-retrieval capabilities now enter the same Web disclosure check before acquisition. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50 natural Web retrieval now applies the existing disclosure check through `routed_web_retrieval` and `topic_source_lookup` capabilities, so the C50 path does not bypass the shared request-protection step. The standard Windows C17 construction build reached its final code-generation output without reported errors; the wrapper did not capture the process exit code. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50 source lookup now derives its reference-time requirement from the shared input capability and typed operation. Definition requests use the same bounded retrieval path as topic requests without a grammar-version or serialized-text substring gate. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r90 lets an ordinary topic question carry a missing local-knowledge need through the shared bounded source retrieval path. The same topic-source capability handles indexed and unindexed terms, with the selected core profile controlling when each capability is available. The standard Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r89 routes operation-classified English conversion requests into the existing typed quantity-conversion parser, so its numeric and unit targets reach the same exact conversion core as question-form requests. Non-quantity format actions continue through the shared chat parser; earlier C50 profiles retain their recorded behavior. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C70.r221 connects multiline natural activity statements on the standard C70 input profile to the shared bilingual event parser before lexical operation parsing. The resulting typed event enters the existing structural candidate resolver; C70.r1-r220 retain their recorded parse contract, and C50 keeps its own versioned route. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r88 routes multiline natural input through the existing shared bilingual event parser before lexical operation parsing. It uses the same context and role resolver as single-line input; earlier C50 profiles and current C70 retain their recorded route. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r87 routes natural-language web actions through the existing session permission, receipt, retry and bounded transport path using the input profile's `routed_web_retrieval` capability. Earlier C50 profiles and the existing C70 session route keep their prior behavior. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r86 sends single-line input through the shared bilingual event parser before lexical operation parsing. A contextually resolved statement reaches the common meaning and role path before an action-shaped verb can claim it; older C50 grammars and current C70 retain their recorded route. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r85 connects Japanese verbs to the existing shared chat operations through an unambiguous bilingual verb frame and its common Japanese meaning. Productive suru glosses normalize in the same action mapping, so synonym coverage comes from the pinned language data rather than another per-verb route. The same versioned capability now enables typed unit conversion before general chat for C50.r85+; earlier C50 grammars and existing C70 behavior remain unchanged. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r84 routes an explicitly language-constrained explanation of an accepted judgment through the shared language projection, carrying the requested locale and style while preserving source references. Typed knowledge definitions stay on the grounded renderer; earlier C50 grammars and C70 retain their prior route. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50 conversation continuation now restores prior judgments from their recorded kind and referenced UTF-8 source span instead of reparsing the prior utterance. Current judgments and archived observations share one source-span resolver; unused state labels and redundant language parsing were removed. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50 activity and contextual follow-up now use the existing typed conversation result block. Core retains source references, tense, polarity, ability, time, and counterpart fields while leaving response rendering to the shared output path; activity-specific prompt branches were removed from Core. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r83 and C70.r220 rank shared surface candidates by source coverage before structural preference, preventing a fully typed partial parse from replacing a candidate that preserves more of the user's input. Earlier saved grammar versions retain their recorded ranking. The standard Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Session submission and saved-state restoration derive C50 and C70 behavior gates from `MdInputProfile` instead of comparing grammar enum values across the session path. C50.r82 and C70.r178 leave omitted Japanese compound-clause subjects unresolved during surface parsing so the existing discourse and verb-role resolver can select among prior participants; earlier grammar versions retain their recorded parse behavior. The standard Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r81 compares the current natural-text parse with the earlier typed, chat, and dialogue parses using the shared structural candidate rank before creating the request. C50.r80 and earlier retain their recorded first-match behavior. The standard Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r80 uses the shared input-profile capability for unnumbered extraction from multi-item prior results, returning to ordinary extraction instead of requiring an item number. C70.r177 keeps the same behavior; explicit ordinal selection is unchanged. Earlier C50 and C70 revisions retain their recorded behavior. The standard Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C70.r177 lets unnumbered extraction from a multi-item prior result continue through the shared follow-up path instead of demanding an item number; explicit ordinals still use the shared selector. Earlier saved C70 revisions retain their prior behavior. The standard Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r79 and C70.r176 carry parsed activity polarity, ability, and future time through the versioned dialogue meaning to the ordinary response path. The response does not treat a negative or ability statement as a completed positive event, and explicit future activity receives a future-oriented prompt. Earlier input revisions retain their prior meaning contract. The standard Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r78 and C70.r175 replace lemma-wide role guessing with one shared profile selected by the bilingual verb candidate and Japanese conjugation. JMdict gloss context maps candidates to WordNet frames; only constraints common to all senses remain as fallback. Older input revisions retain the earlier profile path. The standard Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r77 and C70.r174 keep the shared parser's inline 128-token buffer for ordinary input and expand it only after overflow, bounded by the existing 4,096-byte input limit. The expanded input returns through the same versioned parser; earlier grammar revisions retain their recorded limit. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50/C70 input now preserves long colon-delimited free-text targets as one original span when the shared lexer reaches its 128-token budget; the header and target continue through the same versioned parser without phrase-specific routes. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C60 now shares one 10-second monotonic deadline across all web acquisitions started by a session request, including redirects and automatic topic, research, and news retrieval. No later network request starts after the deadline; the acquisition remains unresolved and independent local work can continue. The Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r76 and C70.r173 refine explicit subject, object, and linked-role type constraints with the overlapping types in the pinned shared verb profile. A disjoint profile keeps the explicit frame unchanged; earlier grammar versions keep their recorded constraints. The Windows MSVC C17 construction build is required; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r75 and C70.r172 complete a shared verb frame's missing link type when its explicit linked role and preposition match the pinned profile. Explicit frame roles and links remain authoritative; prior grammar versions keep their recorded behavior. The Windows MSVC C17 construction build is required; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r74 lets the shared bounded partitioner resolve recognized compound clauses before returning a recognized whole-span clause. Ordered follow-ups stay on the existing dependency path, and colon-delimited free-text sources remain intact; no phrase-specific parser was added. The Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r73 sends imperative conversions with `in` or `into` through the existing typed quantity parser, so they reach the same exact conversion core as question-form requests. Earlier C50 and C70 grammar revisions keep their recorded behavior. The Windows MSVC C17 construction build is required; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r72 lets multiline natural-text input enter the existing shared input path for discourse processing. Earlier C50 revisions keep their single-line contract; C70 behavior is unchanged. The standard Windows MSVC C17 construction build exited 0. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C70.r171 carries the active C50 shared language options through the modern surface parser, so the normal input path uses the same unknown-noun and verb-role interaction settings as input preparation. Saved C70.r1-r170 inputs retain their recorded grammar. The Windows MSVC C17 construction build completed with exit 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

The core now reads version gates from `MdInputProfile`: C70 carries the C50 core baseline while retaining its own active revision, and source selection, saved-context restoration, and specialized processing use that same profile. This removes 338 direct C50/C70 enum comparisons from core logic while preserving their recorded thresholds. The Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

The active input profile now selects the chat language-data version together with its grammar, and the core consumes that shared value for language operations. This keeps saved input revisions bound to their recorded lexical and sense assets without a second revision switch. The Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r71 sends ordinary activity and observation parsing through the same versioned language profile as the request. Earlier C50 revisions and C70 keep their recorded grammar behavior. The Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r70 enables the shared language profile to preserve an unknown noun in a syntactically bounded slot without assigning it a lexical meaning. Older C50 input revisions keep their existing grammar; C70 r169 has not adopted this C50 change. The Windows MSVC C17 construction build exited 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Versioned input-language and conversation capabilities now come from one `md_input_profile` shared by parsing, core decisions, and session handling. Existing C50/C70 revision thresholds and saved-input meanings are preserved; those capability gates no longer live in separate support functions. Functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

English and Japanese clause parsing and English gerund recognition now share one projection of the active language options. Parser-specific flags and saved grammar profiles remain at their existing call sites. The Windows MSVC C17 construction build completed with exit 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50/C60/C70 r169 now rank ordinary chat, contextual selection, registered capabilities, and historical recognizers through one shared structural candidate rule. Previously saved inputs keep the r168 interpretation. The Windows MSVC C17 construction build completed with exit 0; functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C70 r168 first added structural comparison between current and legacy surface parses, while registered capability parsers still returned before that comparison. r169 brings those parsers into the same candidate set; r1-r168 retain their recorded grammar behavior. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C70 r167 routes contextual follow-up questions through the typed prior-source path when the latest context is retrieved evidence. The shared verb-role answer retains a citation to the matching source span and refuses expired external evidence; r166 and earlier keep their recorded behavior. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C70 r166 routes source-backed reason and mechanism questions through the shared contextual answer parser. It returns a parsed answer with the retrieved article citation only when the same predicate and semantic roles match; otherwise the existing cited excerpt remains partial. Earlier input revisions keep their recorded behavior. C70 r165 preserves a multi-clause current parse ahead of a single-clause legacy fallback when at least one clause is typed and every source span is valid. Unresolved clauses stay in the shared compound request, allowing independent typed parts to reach the core while unresolved parts remain explicit. Earlier r164 parsing remains unchanged. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C70 r164 preserves a typed multi-clause current document when a legacy parser yields only one clause. It requires each clause to have an ordered, non-overlapping source span and a resolved type; unresolved parts keep the existing fallback path. Single-clause and earlier grammar precedence remain unchanged. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C70 r163 keeps a fully typed current surface result ahead of the older generic-parser fallback. This preserves operation identity and bindings, including unit conversion, when a legacy recognizer would reinterpret an imperative as generic format conversion. Earlier grammar revisions retain their recorded precedence. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50 R69 and C70 R162 route source-taking follow-ups through one typed context path. The session selects the latest active judgment or evidence record within the current topic, and the request JSONL preserves the matching reference type and ID. Earlier grammar revisions retain judgment-only binding. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50 R68 binds source-taking follow-up actions to the prior chat result through the shared dependency path; C70 R87 and later retain their versioned behavior. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50 R67 routes explicit unit-conversion requests through the existing conversion parser and core before general chat interpretation; non-numeric text conversion continues through the general chat path. C60 topic lookup and additional research share one bounded catalog-to-article path with existing grant, freshness, candidate, receipt, byte-budget, and provenance handling; each caller keeps its own judgment and follow-up. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50 condition statements and quoted operands now use the active request grammar profile through the shared parser, while older saved inputs keep their own grammar revision. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C50.r65 routes an explicitly requested HTTPS source through the existing typed web retrieval path. C50.r66 exposes the same bounded URL-sequence and pending-source continuation parser used by the later C70 web-entry grammar, preserving the request profile when malformed combined input returns to the parser. Both use the existing host grants, redirect policy, receipt, provenance, and saved-state path; older C50 grammar revisions retain their prior parsing contract. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

C60 topic-source and research retrieval now use one catalog selector. Its shared title identity rule treats underscores and spaces alike, matching the existing MediaWiki URL decoder while preserving all other spelling and rejecting missing or ambiguous candidates. The Windows MSVC C17 construction build for this state completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

Contextual item extraction now tries the shared saved-result array selector before a registered specialist continuation; explicit result selection keeps its specialist path first. This preserves the difference between extracting result items and continuing a specialized operation. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

The contextual-result selector now tokenizes with the active C70 input revision, so its fast path shares the same versioned productive verb grammar as ordinary input. Historical revision calls keep their own grammar revision. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

The shared surface parser now accepts colon-delimited action-prefix bodies in C50 profiles that enable free-text translation, preserving the body as an original-text span and reusing the existing translation path. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN. C50, C60, and C70 remain OPEN.

The shared topic-knowledge path now routes missing local definitions, explanations, reasons, and mechanisms through one bounded exact-title source lookup. Definitions retain definition evidence; other topic actions return the matched article lead with provenance as a partial result, without presenting it as a synthesized causal answer. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

The shared contextual-question grammar now handles a prior-discourse referent before a wh-question in both C50 and C70 profiles. C50.r64 adopts the existing C70.r138 behavior through the shared feature mask; older recorded grammar profiles retain their previous interpretation. The Windows MSVC C17 construction build is required; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

Ordinary input that cannot be connected to a supported operation now receives a direct clarification request for the intended task and subject. The shared unresolved path does not claim the input was understood or answered. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC and QA remain NOT_RUN; C50, C60 and C70 remain open.

C60 dispatches definition lookup, additional research evidence, and dated news retrieval through one typed `外部取得` action. News targets and research/definition payloads come from the judgment plan; the session no longer infers retrieval work from reason strings or reparses the original input. Current C70 input now resolves registered typed capabilities before falling back to a generic chat parse, while explicitly bound chat sources and prior-result targets retain their parsed targets. This removes the revision-gated early return that discarded typed matches. The Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C70.r161 carries C50's contextual yes/no answer capability into the current ordinary input through the shared feature mask; C70.r160 retains its recorded contract. The Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r62 routes Japanese and English chat verbs through the shared source-derived verb-frame and meaning path, including productive Japanese conjugations and ambiguity checks. It reuses the existing operation and meaning tables; earlier C50 grammar contracts remain versioned. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r63 routes otherwise generic activity statements through the shared bilingual dialogue event parser, preserving source spans and semantic roles for the conversation-state core. Explicitly typed operations keep priority; earlier C50 grammar contracts remain versioned. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

The shared dialogue event parser now uses the same 4096-byte input limit as the C surface parser, so longer ordinary statements keep the common semantic-role path instead of falling back at an unrelated 800-byte cap. No phrase-specific parsing was added. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN.

C70.r160 carries C50.r63's shared activity-event parsing into the current natural-input contract through the common surface profile. Both grammar families use the same activity-event capability; the parser preserves explicit operations, source spans, and semantic roles. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C60 now uses one shared 900-second policy constant for generated retrieval follow-ups and core-side reuse of definition evidence. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C60 reuses a cached web receipt only after a successful response and content interpretation. Failed, unsupported, empty or malformed acquisitions return through the existing bounded retry and Retry-After path. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC and QA remain NOT_RUN, and C50, C60 and C70 remain open.

C50.r61 routes unqualified item extraction from the latest judgment through the shared saved-result selector. It uses the same selector as later C70 input while keeping registered specialized continuations in C70. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r60 lets the shared contextual-answer path use prior same-conversation natural activity and observation utterances for supported Japanese and English contextual questions, alongside adopted judgments. It retains the originating judgment reference; earlier C50 grammars and C70 input behavior remain versioned. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r59 routes direct Japanese and English yes/no questions through the shared verb-role contextual-answer path. It compares an unambiguous earlier natural-language utterance, including its polarity, and identifies the response as a comparison with what was said rather than independent fact verification. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C60 applies one 900-second freshness bound to reusable natural-language web receipts, including direct sources and catalog candidates. Same-resource results reuse the existing permission and provenance path; expired evidence is reacquired through the normal bounded port. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r58 carries the parsed greeting kind, source language, and original span in the common dialogue meaning JSONL. C70.r159 lets the core render that typed meaning for current natural input without reparsing the utterance; earlier grammar contracts retain their behavior. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r57 carries the input parser's typed interaction and self-state meaning, including source spans, in the common request JSONL. C70.r158 enables that contract for current natural input so the core consumes the parsed meaning without reparsing the same utterance; earlier saved grammar contracts retain their behavior. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r56 extends source-derived two-word English predicates with the shared object-before-particle construction when the verb frame admits a direct object. C70.r157 enables it for current natural input; older saved grammar contracts retain their behavior. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r55 adds source-derived multiword English predicates to the shared bilingual grammar. It matches the inflected first word and the attested phrase tail as one predicate; C70.r156 enables the same path for current input, while older saved grammar contracts retain their behavior. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r54 resolves contextual quantity questions through the shared bilingual verb-role parser and the existing typed quantity projection. It answers only when one supported quantity maps uniquely to the requested role; ambiguous or absent values remain unresolved. C70.r155 enables this for current natural input while earlier input contracts keep their stored behavior. The Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C60 reuses valid previously acquired definition evidence through the same source reference returned for a new retrieval; the original request is reassessed against either result. The Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C60 news retrieval also treats a valid cached article as acquired evidence and reassesses the original request through the same core path as a new article body. The Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C70.r154 connects ordinary definition requests for terms absent from the local common-noun index to the existing bounded source lookup. It forwards only the parsed target span through the existing privacy, host-grant, source-evidence, and core-reassessment path; older grammar revisions retain their recorded lookup scope. The Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50の共通会話引用は、257バイト以上の発話を丸ごと落とさず、UTF-8文字境界で省略記号付きの範囲表示を行う。Windows MSVC C17標準ビルド完了（exit 0）。機能確認・QC・QAはNOT_RUN。C50・C60・C70は未閉包。

C60 keeps up to the existing 3072-byte source excerpt budget for long `text/plain` pages, with a UTF-8 boundary. Older saved 1500-byte plain-text excerpts remain reusable only when their bytes and source span match the content-hashed entity prefix. The Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C70.r153 sends leading chat actions through the shared clause parser before accepting a generic chat result, so a structurally complete typed operation keeps its meaning. Earlier grammar revisions retain their versioned behavior. The Windows MSVC C17 construction build is required for this change; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r53 connects semantic comparison to the same pinned verb-role profiles used by the common language path; C70.r151 enables it for current input while earlier contracts retain their behavior. The Windows MSVC C17 construction build is the construction step for this change; functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r52 extends the shared quantity parser to bounded English integer words, so written numbers and numeric figures reach the same amount span in ordinary requests; C70.r150 enables the contract for current input while earlier contracts retain their behavior. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r51 regenerates recognized polish from parsed meaning and leaves unparsed polish unresolved; contextual drafts require a parsed source before they can be copied as complete. C70.r149 enables this contract for current input; earlier input contracts keep their prior behavior. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r50 places semantically aligned value-difference passages in the same comparison group and marks both as different; incomparable quantities remain in separate groups. C70.r148 enables this organization for current input while preserving prior contracts. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r49 pairs passages whose shared semantic roles carry unequal typed values and reports them as a difference; missing or incompatible values remain incomparable. C70.r147 enables this distinction for current input while preserving earlier contracts. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r48 carries typed quantities into the shared semantic comparison and organization path, assigning them through source spans to parsed semantic roles and comparing known units with the existing exact converter. Missing values, unsupported quantities, and incompatible units remain incomparable; earlier input contracts retain their stored behavior. C70.r146 enables this path for current input. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC, and QA remain NOT_RUN, and C50, C60, and C70 remain open.

C50.r47 identifies exact repeated source passages as wording matches even when semantic parsing is unavailable; C70.r145 introduced this behavior and C70.r146 retains it while C50.r46 and C70.r144 keep their recorded semantics. C50.r46 adds semantic organization of source passages through the shared language-meaning path. It groups equivalent content, distinguishes polarity and qualified matches, and keeps incomparable passages with their source evidence. Earlier versions keep their recorded line extraction. C50.r45 extends the shared compositional language path with bounded nominal-relation chains and partial translation that preserves OR-linked alternatives. C70.r143 passes the initiating grammar through definition-evidence retrieval, so the original request is re-evaluated with the same semantics after evidence returns to the judgment core. Earlier input versions retain their recorded capability masks. C50.r43 enables contextual time, reason, and manner questions through one input-version capability mask shared by the surface parser and judgment core. C50.r44 connects ordinary dialogue events, contextual result selection, and pending-message continuation through one shared conversation-state capability boundary; C70-only capabilities remain version-gated. The Windows MSVC C17 construction build completed (exit 0); C50 and C60 remain open, and C70 remains open pending both prerequisites. Functional checks, QC, and QA remain NOT_RUN.

Contextual who/what/which/where questions now use the shared bilingual question parser before entering the existing contextual-answer path. Time, reason and manner forms follow their established input-version capabilities. This replaces separate input-layer question-word counting; functional checks, QC and QA remain NOT_RUN.

The C50 consultation path now keeps the user's actual question in the shared conversation state and uses it in the rendered follow-up, instead of discarding it after input validation. The Windows MSVC C17 construction build completed (exit 0). This extends the existing dialogue JSONL path; C50/C60 remain open, C70 acceptance remains open, and functional checks, QC and QA remain NOT_RUN.

Natural free-text discourse replies now resume the originating question when exactly one free-text question is open, even if unrelated typed questions remain pending. If multiple free-text questions are open, the shared path lists their IDs and asks which one the reply addresses. The shared question lookup, rerun and draft-message paths preserve the reply's source range and context. The Windows MSVC C17 construction build is the construction step for this change; C50/C60 and C70 acceptance remain open, and functional checks, QC and QA remain NOT_RUN.

Ordinary C50 activity responses now use a core-selected semantic role as the follow-up focus; the output layer only renders that selection. This reuses the existing bilingual event and conversation JSONL path without verb-specific routing. If no resolved non-subject role is present, the existing general follow-up remains. The Windows MSVC C17 construction build completed (exit 0); C50/C60 remain open, and functional checks, QC and QA remain NOT_RUN.

The shared clause parser now gives fully specified direct operations precedence over generic specialized interpretation, preserving concrete roles before fallback. The Windows MSVC C17 construction build after this change completed (exit 0); C50 remains open, and runtime checks, QC and QA remain NOT_RUN.

C50's shared cross-sentence omission resolver now uses a bounded subset DP over at most seven role slots (128 states), replacing recursive assignment enumeration. When compound output is reduced to fit the result budget, dependency closure now retains unresolved prerequisite parts or stops their dependents instead of leaving a dangling partial result. The Windows MSVC C17 construction build for these changes completed (exit 0); C50 and C60 remain open, and functional checks, QC, and QA remain NOT_RUN.

C60 now discovers same-host RSS/Atom links from granted HTML sources, fetches the selected listing through the bounded web port, and uses its publication time when an article page omits one. A host grant remains permission only; a news request supplies the intent, `--news-feed` can pin a listing URL, and a grant without that option starts discovery at the host root. The implementation uses the existing candidate, receipt, byte-budget, and provenance paths. The Windows MSVC C17 construction build completed (exit 0). This closes the feed-discovery construction unit; C50 and C60 remain open pending their full engineering exits. CLI functional checks, QC and QA remain NOT_RUN.

Development snapshot 0.1.0-dev.C90 (input contract C70.r142). C70.r142 applies the shared C50.r45 compositional translation grammar to current input while preserving older versioned behavior. C70.r141 resolves an imperative `from` as a source unit or an explicit document using the existing typed operand parser; prior input versions retain their existing binding. The same exact unit-conversion core handles both paths. The Windows MSVC C17 construction build completed (exit 0); functional checks, QC and QA remain NOT_RUN. C70.r140 routes “following text” and Japanese “次を／次の文章を” to the free-text source and keeps an explicitly parsed source-dependent request ahead of legacy event classification; earlier input contracts retain their stored parsing behavior. The Windows MSVC C17 construction build completed (exit 0); one ordinary UTF-8 CLI construction input, “次を英語に訳して。マヤはケンに本を送りました。その後、お礼を言いました。”, produced “マヤ sent the book to ケン. Then マヤ said thanks to ケン.”, retaining the omitted subject and recipient from context. This closes only this route; C50 and C60 remain open, and C70 acceptance remains open. Functional checks, QC and QA remain NOT_RUN. C70.r139 keeps an explicitly typed latest-judgment chat target ahead of a context-free legacy event and lets the shared result extractor materialize typed semantic `成果` as well as `成果ブロック`; earlier input contracts retain their stored parsing behavior. C70.r138 routes anaphoric topic questions through the shared parser and persisted-judgment validator; when no typed contextual answer is available, the accepted prior result, applicable knowledge notes and citations return through the shared history path. The Windows MSVC C17 construction build completed (exit 0); one ordinary two-turn CLI construction observation returned the prior definition with its applicable note and citation, then extracted that definition through the following natural-language request (`CHAT_EXTRACTED`). The knowledge output now renders typed answer text without exposing internal concept/relation IDs. This closes only this result-reuse route; C50 and C60 remain open, and C70 acceptance remains open. Functional checks, QC and QA remain NOT_RUN. C70.r137 routes explanations of the immediately preceding unresolved result through the shared chat-history selector, including a held judgment; earlier input contracts retain their prior selection behavior. The Windows MSVC C17 construction build passed; one normal CLI construction observation returned the preceding request and hold reason. Functional checks, QC and QA remain NOT_RUN. C70.r133 carries disjunctive alternatives through the shared partial-translation path and records them as the existing logical disjunction relation. The Windows MSVC C17 standard build is the construction step for this unit; runtime, functional checks, QC and QA remain NOT_RUN. The C17 common route now sends unqualified item extraction of an accepted judgment through registered capability continuations and the shared result selector, then falls back to ordinary chat extraction when neither applies. C70.r136 binds grouped observations to the two system names already stated by the mass-ratio request, using the existing typed model. The Windows MSVC C17 construction build passed; CLI use, functional checks, QC and QA are NOT_RUN. C70.r135 unifies orbital role parsing and connects grouped binary observations through entity ownership and shared separators to the existing typed mass-ratio model. The Windows MSVC C17 construction build passed; CLI use, functional checks, QC and QA are NOT_RUN. C70.r134 binds the historical gamma-gamma pair-threshold input to the shared two-photon model and records its head-on assumption. C70.r134 binds the historical gamma-gamma pair-threshold average-photon input to the shared two-photon model and records its head-on assumption. The Windows MSVC C17 construction build passed; runtime, QC and QA are NOT_RUN. C70.r133 computes bounded two-angular-momentum product-basis probabilities from the exact finite 3j sum in the shared rational core; twice-quantum-number inputs are capped at 64 for multi-outcome calculations. The Windows MSVC C17 construction build passed; runtime, QC and QA are NOT_RUN. C70.r132 carries up to the relation core's bounded eight AND-connected premises from natural-language rules; earlier input contracts retain their recorded premise limits. C70.r117 shares full and contracted what-is question parsing across unit conversion and conversation follow-ups; earlier input contracts keep their stored grammar. The C17 implementation has its own build, CLI, public C API, and conversation state. A shared operation contract marks source-dependent chat actions; omitted or anaphoric sources bind to the latest active judgment in the same topic, or to the preceding clause when the input orders the action after it. Japanese action parsing uses the language layer's conjugation table for dictionary, te, negative, polite, imperative, and volitional forms. Input contracts through C70.r93 retain their prior action parsing. English and Japanese inflected action words resolve through shared bilingual verb frames; when several longest English frames share one Japanese meaning, R99 uses that meaning only if it maps to one chat operation, and tied Japanese frames with different operations remain unresolved instead of depending on table order. R102 builds self-state responses from shared tense and polarity fields while earlier input versions retain their stored wording. R101 binds only omitted roles shared by all equally preferred assignments, leaving ambiguous roles unresolved; R100 partial translation retains a grammatically bounded unresolved nominal with its role and source range, and unresolved nominals do not become discourse referents. Omitted sentence participants resolve through the same verb argument frames used for explicit roles. From C70.r97, clause selection uses explicit subject, object, and other role evidence to prefer compatible verb frames and narrow complete noun-sense candidates; unresolved or tied evidence remains unselected. From C70.r98, the shared Japanese and English grammar preserves nominal relation chains of up to five nominals; earlier input contracts retain their existing grammar version. Explicit topics and interrupted topics remain distinct. Natural definition and explanation requests with an original-text target enter the existing knowledge evaluator through the same topic path. From C70.r113, English and Japanese sentence-spanning omissions use the shared verb-role resolver; ambiguous role assignments remain unresolved. From C70.r114, unquoted text supplied as the source of a translation request binds to the shared language translator as original text, while resolved document and prior-result references retain their reference targets. From C70.r115, attached option updates use the shared inflected revision-action grammar instead of a fixed list of update and correction endings. From C70.r116, a shared conversational selection event first enters a registered capability continuation, then falls back to the common prior-result selector.

From C50.r42, free-text translation sources and sentence-spanning omitted roles use the shared bilingual grammar and verb-frame resolver. Earlier input contracts keep their stored grammar.

Register a relation rule as a conversation assumption with `Register rule: for any X, if X is a cat, then X is an animal.` or `規則として登録：任意のXについて、Xが猫なら、Xは動物です。`. The subject in both clauses must match the declared variable. To require a registered condition, put `if condition-1 then` or `condition-1なら、` before the registration request and use the condition's actual ID.

Acceptance of the full set of C70 inherited capabilities remains open.

The C70.O03 handoff index is [C70_C80_HANDOFF.jsonl](docs/C70_C80_HANDOFF.jsonl). It points to the 19 lineage entries whose route names C80; the lineage file remains the sole source of capability details. This index does not mark C80 complete.

The [lineage register](docs/C70_LINEAGE.jsonl) contains 94 historical records across several stages. Its current C-status totals are 4 connected, 77 partially connected, 10 implemented with standard-build evidence but runtime NOT_RUN, 2 not implemented in C, and 1 historical non-success; these are not C70 acceptance totals. The recorded routes place 64 records in C70 direct execution scope, one schema-migration record in the C70-to-C80 handoff, and 29 in other stages. Only 45 of the 64 direct records currently carry a C70-specific confirmation reference; the other 19 have no such reference. C70 remains OPEN, as do its C50 and C60 prerequisites. The current-state row in [the handoff index](docs/C70_C80_HANDOFF.jsonl) is based on `fdfdb51f5ad406d96cd47fc4c20cba16879248c9`; the older closure at `a21eed85` is historical and does not supersede it.

Specialized registrations obtain historical IDs from one shared many-to-many link table in the C core. These links describe the registered processing path; they do not close unconfirmed or otherwise unresolved lineage records.

Question-based role rewrites parse the replacement in the question language and match unedited participants through the shared nominal-description rules, preserving the original predicate and other roles.

## Windows

Use Visual Studio 2022 Build Tools with MSVC and the Windows SDK. From this directory in PowerShell:

```powershell
.\build.cmd
.\build\minidora.exe --version
'13 * 17' | .\build\minidora.exe
```

Run the executable without arguments for the interactive CLI. Input and JSONL use UTF-8. The bundled source-linked knowledge pack loads from the executable's ../data/knowledge directory; --knowledge DIR selects another pack. Use --lang en for English output and --output jsonl for decision records. Pass --state conversation.jsonl to save and resume a conversation.

`--attach FILE` is the legacy spelling of `--document FILE`; both use the same C document reader, evidence path, page and worksheet options.

## POSIX

Run `sh build.sh` from this directory with a C17 compiler. The executable is `build/minidora`. Linux HTTPS uses libcurl 8.5 or later and the system CA store. Install the development package for the system C compiler before building. Windows uses WinHTTP and the system ICU library. On Linux, the online build also needs ICU development files (`pkg-config icu-i18n`) for Unicode normalization and checking user-declared private values before transmission. Offline sessions can read saved receipts.

## Embedding

The same header exposes `md_wasm_evaluate` for one bounded, import-free export. `MD_WASM_EXTERNREF` carries a caller-owned opaque pointer through `MdWasmValue.bits` as a `uintptr_t` value; the interpreter does not dereference or retain it.

The public C17 interface is `include/minidora.h` (`MINIDORA_C_API_VERSION`). Both build entries produce a static library alongside the CLI: `build/minidora.lib` on Windows and `build/libminidora.a` on POSIX. Link an application against that library and call `md_session_open`, `md_session_step`, `md_session_history`, `md_session_cancel`, `md_result_release`, and `md_session_close` to use the same session core as the CLI. A normal session loads the bundled knowledge pack from the host executable's `../data/knowledge` directory; `md_session_open_configured` accepts an explicit pack directory. Input text is UTF-8 and `md_session_step` reads the supplied byte span during the call. Release each `MdResult` with `md_result_release`; its returned strings do not borrow the input buffer. Session-owned binary results remain valid until the session closes. `md_session_cancel` records cancellation through the core for the selected result and its dependent results; it does not interrupt a C call that is already running. `md_state_file_is_sqlite` read-only checks either a SQLite file or a Rust-style state root containing `state.sqlite3`.

The same header exposes local voice input: `md_voice_recognize` reads a WAV path or `md_voice_recognize_bytes` reads caller-owned WAV bytes using the caller-supplied pinned Julius assets directory. Either returns an `MdUtterance` with its transcript, source SHA-256 and frame count; `md_session_submit_voice` and `md_session_submit_voice_keyed` pass that utterance through the same session judgment path as text. To render an adopted answer, first resolve its judgment ID with `md_session_answer_text`, then pass the returned text to `md_speech_wave`. Release both returned buffers with `md_memory_release`, which uses the library's allocator. These C calls do not retain the input utterance or write a WAV file; the Windows speech backend uses an installed desktop voice.

The local browser listener accepts text-only `RequestEnvelope` input at `POST /v1/execute` and `POST /v1/execute/stream`, using the configured actor, conversation and locale. Start it with `--asr-assets ABSOLUTE_DIR` to show a WAV file picker, enable microphone recording, and enable the legacy `POST /v1/execute/wave/stream` request (`actor_id`, `case_id`, `input_id`, `input_version`, numeric `wave` bytes and the default `budget`). Microphone capture is converted to the same mono 16 kHz signed 16-bit PCM WAV format, up to the request budget; file and microphone input use the same pinned local Julius assets as `--listen`. The final `minidora-stream/v1` event includes the C decision wire and recognized text; the keyed session digest binds the transcript, WAV digest, recognizer version and frame count. `GET /health` identifies the C API. Set `MINIDORA_API_TOKEN` to 32–256 printable ASCII bytes without spaces to let a local API caller use `Authorization: Bearer TOKEN`; otherwise the process generates a token for the bundled browser client. Requests use the default resource budget and empty permissions. Attachments, purpose, per-request path grants and non-default budgets are rejected explicitly. The response uses the versioned C result envelope (`minidora-c/v1`); stream routes emit `minidora-stream/v1` provisional, invalidation and final events, retaining the full C decision wire as `c_wire`. Text and wave routes call the same keyed session operation as the CLI. The authenticated `POST /v1/cases/history` and `POST /v1/cases/fork` routes use the same C session journal and return `minidora-cases/v1`; C result IDs retain their `judgment-N` form. A fork is saved beside the configured state file as `<state>.case-<case_id>.jsonl`. The listener still binds only to IPv4 loopback and checks the request host.

```c
#include <stdio.h>
#include <string.h>
#include "minidora.h"

int main(void) {
    MdSession *session = md_session_open("example-user", "example-case", "ja");
    if (!session) return 1;
    const char *input = "13 * 17";
    MdResult result = {0};
    MdStatus status = md_session_step(session, input, strlen(input), false, &result);
    if (result.text) fputs(result.text, stdout);
    md_result_release(&result);
    md_session_close(session);
    return status == MD_ERROR;
}
```

Build the CLI and library first. The Windows build completed on 2026-12-10 with Visual Studio 2022 Build Tools, MSVC 19.44.35229.0 (toolset 14.44.35207, x64); `build.cmd` uses `/std:c17 /utf-8 /W4 /WX /O2 /MT`. For MSVC embedding, compile with `/std:c17 /MT /Iinclude` and link `build\minidora.lib`. On POSIX, use `-std=c17 -Iinclude` and link `build/libminidora.a` with the same optional system libraries enabled for the CLI build. `MdStatus` reports the API call outcome; inspect the returned wire/state fields for the core's specific decision or hold reason.

The public C API and local text request endpoint are connected to the same session core. The endpoint accepts the text-only subset documented above. A supported Rust SQLite store can be opened read-only as inherited history; C creates or reopens a separate JSONL sidecar for new turns, leaving the database and blobs untouched. `md_session_lookup_input` resolves a stored legacy input ID and version, while history selection retains the original Rust result ID. Legacy result records expose their stored calculation and compact evidence display (source URI, observation time, status, body hash, and extracted text) in the C judgement wire; raw response bodies remain only in the unchanged source store. A matching keyed resubmission returns the inherited result without executing it again. Unsupported or damaged stores are rejected before the sidecar is opened. This is a read-only compatibility entrance, not an in-place migration; full C80 operation remains open.

## Local browser interface

The browser interface is an explicit mode on the same executable and session core. On Windows, run `build\minidora.exe --browser --state conversation.jsonl`. It prints `http://127.0.0.1:17770/`; open that address in a browser. Choose another loopback port with `--browser PORT`. The server binds only to IPv4 loopback, checks the request host and per-process token, and stops when the process is interrupted. Normal CLI startup does not open a listener. The state file is required so request IDs and results survive a retry or process restart. Use `--lang en` for English labels and responses. A supported Rust SQLite file or a state root containing `state.sqlite3` is read-only and supplies inherited history; new C records go to an adjacent JSONL sidecar. Unsupported or damaged stores are refused without modification. No in-place migration is performed.

The page submits each turn through the existing keyed session operation, so retrying an uncertain network response reuses the same request ID. It reads the saved case history and renders returned text as text content. When a saved judgment has a valid WAV artifact, the browser can retrieve it through the same-origin authenticated session and play or download it; no separate speech generator is added. The authenticated case API also exposes paged history, inherited branch history and fixed-point forks for local clients. File uploads, browsing from other devices, and remote access are not provided by this local interface.

## Hosted preview candidate

`package/huggingface/stage.ps1` creates a C-only Docker Space candidate under `dist/huggingface-preview`. The candidate builds and runs this same C core on port 7860; its explicit `--preview` entry binds to the container interface. Each browser gets a random HttpOnly cookie and a separate temporary JSONL journal. The preview allows up to 16 visitors and 4 KiB per input. API requests open journals up to 1 MiB; one accepted turn may cross that ceiling, after which later API requests are refused. Visitors are no longer accepted after 30 minutes idle; expired files are removed during the next visitor admission or graceful shutdown. It exposes no document upload, local outbox, arbitrary local path, or granted web host. Those preview limits do not apply to the desktop CLI. The candidate is not published or deployed.

See the [Japanese user guide](docs/USER_GUIDE_JA.md) and [English user guide](docs/USER_GUIDE_EN.md) for installation, restart, embedding, errors, and limits. The Windows installer source and build entry are in `package/windows/`; the installer itself is generated locally in `dist/`.

## Conversation history and short texts

- Name a previously discussed topic to revisit it, even after unrelated calculations. For example, `さっきの虫の声の話に戻るけど、今朝は聞こえませんでした。` links the new remark to an earlier matching report in the same conversation. If multiple reports fit, the response asks which one you mean.
- A repeated activity remains one shared topic across time modifiers; a topic-only follow-up asks for clarification when several records fit, while a more specific quoted utterance selects its own source.
- Common English and Japanese greetings retain their time-of-day meaning when translated.
- Concise rewrites keep English determiners and can join adjacent clauses when the source explicitly links them and their subjects match.
- In a supported English event sequence introduced by `Then`, an omitted subject carries forward from the last asserted clause; explicit commands stay commands.
- Japanese draft requests keep recognized audience, purpose, and deadline as metadata; when content is missing, the CLI asks for that content.
- Verb-specific argument frames use one shared subject, object, and recipient path; `tell` and `say` accept content arguments rather than physical artifacts.
- The same clause parser also consumes pinned JMdict/WordNet verb and JMdict adjective/adverb projections; ambiguous mappings and inflections not covered by the pinned data or common productive rules remain unresolved, and the versioned modifier index is shared by ordinary noun phrases, predicates, and verb modifiers.
- `短い童話を書いて。主人公は澪。舞台は岬。小道具は鈴。読者は幼児。本文は三文。` composes a labeled fictional narrative from the specified brief. `その物語を二文にして` changes its length. A brief supports one to eight sentences and up to three props. The JSONL result contains the plot, ordered events, source references and text.
- `「図書館は明日9時30分に開館しません。」をスペイン語に翻訳して` translates a supported short sentence. `Haz esa traducción más informal.` revises the register of the earlier translation in the same conversation. Unsupported words and unresolved tense are reported.

From C70.r104, natural-language work plans with explicit durations can omit a deadline and still receive a dependency-based schedule; feasibility remains undetermined until a deadline is supplied. Optional predecessors and staffing route through the shared dependency planner. From C70.r105, natural-language updates to named task duration or staffing and to shared deadline, staffing, or parallelism reuse the same prior-plan revision and dependency evaluator. From C70.r106, common edit/change actions can revise the latest plan through the same typed result path, and plan-field follow-ups can omit the plan name. From C70.r107, the same revision-action semantics serve plan and draft revisions; English revise/modify/update/adjust and Japanese 修正・更新・改訂・直す use the shared revision-action and language-inflection path, while earlier input contracts retain their prior vocabulary. From C70.r108, plan revisions can change a task predecessor through the existing typed dependency-plan update, independently of changing its duration. C70.r109 answers Japanese and English time follow-ups from the shared contextual-answer path, using the parsed statement time and the same verb and role matching as entity questions. C70.r110 answers reason follow-ups by resolving the nearest stated causal qualifier for the matching event through that same context path; absent or conflicting reasons remain unresolved. C70.r111 answers Japanese and English manner follow-ups through the same verb and role matching, using only explicitly stated, unambiguous manner evidence.

## Development status

Without `--state`, the ordinary CLI saves each conversation under the current user's local application-state directory, separated by actor and `--case` ID. On Windows this is `%LOCALAPPDATA%\MINIDORA-C-BETA\state\<actor>\<case>.jsonl`; on POSIX it is `$XDG_STATE_HOME/MINIDORA-C-BETA/state/<actor>/<case>.jsonl`, or `~/.local/state/MINIDORA-C-BETA/state/<actor>/<case>.jsonl` when `XDG_STATE_HOME` is unset. Reopen a conversation with the same actor and case ID. An explicit `--state FILE` continues to use that file.

The Windows CLI handles local arithmetic, grounded knowledge, and supported Japanese and English conversation, translation, and drafting. Translation can return supported passages with the original text of unresolved passages. Predicate argument constraints help distinguish passenger transport from other objects and recover a unique, supported participant from earlier sentences. Drafts can ask for missing content, resume from the question ID, and reapply style to a completed draft. Extraction can select passages by an explicit focus, with source positions included in JSON output. A compound request can translate the selected summary of an earlier part while retaining its source reference. The CLI can answer supported everyday statements about how someone is doing and solve supported totals of quantities with a common unit. Comparison labels follow the output language while source passages retain their original wording. Supported translation can preserve up to five linked nominals in Japanese and English and carry a unique referent across sentences. A natural correction can update a named quantity group when the original group and unit are supported by the saved conversation. Supported drafting requests can combine an audience, source text, exact body sentence count, tone, and a literal exclusion. Style revisions can retain the original draft and its source positions. Supported conversations can respond to a check-in, acknowledge a reported activity, and follow a recent report within the same saved conversation. Supported translation requests preserve the difference between a state, a change, a continuing state, and a location. They can take a target language before a single quoted passage or after it. A request for more detail can use an accepted result from the preceding turn and show its original passage, calculation, or recorded explanation evidence. A reused passage retains its source positions. Supported count questions can add up to eight independently identified groups of the same item and unit. A correction can update a named group, keeping the original and revised source ranges. Comparison can align supported statements by content and preserve polarity and both source ranges. Unsupported passages are marked separately when a meaning comparison is available. Summaries can consolidate statements with the same established meaning and retain equivalent source ranges. Translating a summary can carry those references into the transformation. Within a compound result, transformations retain their original evidence ranges. In new compound requests, if the combined results exceed the storage limit, the engine checks which completed parts fit together while preserving their dependencies. Affected parts are reported separately. Partial translations can keep an unresolved noun in the original language along with its role and source position. Supported Japanese and English requests can subtract quantities with the same unit and retain the source position of each operand. Supported counting questions can derive a remainder or an inclusive total when the source establishes a shared whole and its subset or removal. The conversation retains unresolved counting goals so a later request for the total uses the current question. Translation checks the WordNet ancestry of supported noun senses when a verb requires an animate participant. When linked conversation judgments need to be re-evaluated and their full results exceed a journal record limit, the journal keeps bounded replay references and a consistency check. Reopening reconstructs the affected results from the original scoped requests. In supported Japanese requests for English translation, completed actions can use a passive construction when the source leaves the agent unexpressed. Unresolved counting questions retain their scope for later turns. The native Windows build covers the C50 general conversation milestone. Meaning comparisons can report a shared predicate and roles while retaining unspecified number or reference. When a configured knowledge pack supports a scoped counting question, the answer retains its value, unit and sources on follow-up. Japanese drafting distinguishes a supported reader, deadline and topic. Open-domain or ambiguous inputs may retain unresolved parts with their original text. Unsupported syntax and ambiguous meanings can be left unresolved.


The C50 path can answer a supported who/what/where role question from the immediately preceding natural statement when the predicate and requested argument role resolve uniquely. It reuses the shared verb argument profiles and records the source judgment as a dependency; it leaves unresolved roles open.

## Sharing a scoped premise between conversations

Create a local directory for the actor's journals. Start the CLI with `--actor-memory DIRECTORY --actor reader --case first`. Enter `[scope=庭] ミナは動物です。` to record a premise and `会話をまたぐ記憶をオンにして` to enable sharing. Open the same directory and actor with `--case second` and enter `[scope=庭] ミナは動物ですか？`. The judgment identifies the source case and revision. Enter `会話をまたぐ記憶をオフにして` to return to case-local recall. The actor-memory directory supplies the state path for each case. One actor journal can record up to 127 sharing operations, including scoped premise requests and queries.

## Definitions from published sources

With the bundled knowledge pack and an explicit Wikipedia host grant, ask a definition question at the normal prompt. For example, start `build\minidora.exe --knowledge data\knowledge --state sea.jsonl --allow-web ja.wikipedia.org` on Windows and enter `藻場とは何か。`. The core first checks local knowledge. For a supported dictionary heading it can then search for the matching article and retrieve its text. The answer records the source, retrieval time, content digest and cited range. Reopen the same state and enter `引用形式にして` to cite that answer. An ambiguous page, failed request or missing article text leaves the definition unresolved. A value the user marked private in the conversation is withheld during outgoing lookup.

A short translation can combine a date or weekday with an explicitly qualified time. For example, `次の文をスペイン語から日本語に翻訳して：El tren sale el lunes a las 8:00, pero el autobús no sale el martes.` retains both clauses and the unspecified time of day.

## Calculating a result in stages

Enter a goal, named quantities and arithmetic rules on one CLI line. MiniDora computes the quantities needed by the goal in dependency order. The journal records the input revision and intermediate values. For example, the following input produces 14.

```text
段階計算 {"目的":"請求額","入力版":1,"初期予算":1,"予算増分":1,"入力":{"個数":3,"単価":4,"送料":2},"作用":{"請求額":["加算","小計","送料"],"小計":["乗算","個数","単価"]},"検算":14}
```

The supported rule operators are `加算`, `減算`, `乗算` and `除算`. The evaluator supports exact numbers, a maximum of 16 rules, extensions of the initial step budget after required intermediate results, and an optional exact check. Set `最大作用数` to lower the hard limit of 16 computed results. In the same conversation, use `段階計算を再開 {"入力版":2,"入力":{"個数":2,"単価":6,"送料":2}}` to replace the input quantities and compute the goal again. A revision must change a quantity used by the goal. A missing value or failed check is recorded in the judgment. The English request prefixes are `evaluate goal` and `resume goal`.

Typed goal calculations can also read JSON values from documents and accepted judgments. Objects, arrays and `null` remain JSON values through checks, results and later JSON-pointer reads. A retained JSON value is limited to 1,535 bytes.

## Specialized operations

The Windows CLI supports exact rational arithmetic, averages of up to eight explicit values, and unit conversion with the bundled knowledge pack. Conversions use compatible, applicable unit ratios and retain their sources. A request such as `Convert 599 m from the document to km.` also checks for one occurrence in the selected material and keeps its source range.

An explicit request such as `Fetch "https://host/path".` uses the existing HTTPS authorization and journal. Use `--state FILE --allow-web HOST` to permit that host. Fetched material can be reused across processes. `Convert the CSV in the document to JSON.` preserves cell values, order, and UTF-8 source ranges. `Show the CSV in the document as a table.` uses the first row as the header.

`Save judgment-N.` writes an accepted result as UTF-8 JSON when started with `--state FILE` and an effect grant. `--effect-outbox DIR` selects a generated filename in an existing directory. `--effect-file PATH` grants and selects one exact absolute local path; repeat `--allow-write PATH` to authorize additional exact paths, with the first `--allow-write` path as the default when `--effect-file` is absent. Each parent directory must already exist. An exact target is created once and never overwritten; the journal records its receipt, and recovery only inspects the same target. `--output PATH` selects a granted path at startup and never authorizes a write by itself. In the interactive CLI, `/output PATH` selects one granted file for the next request and `/output off` disables exact-file output. `--output text` and `--output jsonl` retain their format-selection behavior. Bounded inputs and results can be declined when a required source, unit relation, or capacity is unavailable.



Use `Read JSON pointer "/items/0/amount" from the document and multiply it by 2.` to select a JSON value and calculate with it. The result retains the original number spelling and byte range. For an HTTPS source with an unchanged text body, it also gives the corresponding original response range and content hash.

`Group the CSV in the document by "team" and summarize "score".` computes exact count, sum, average, median, min, max and variances. It uses applicable unit ratios for mixed lengths. `Join the CSV in evidence-1 with evidence-3 on "id".` matches decoded keys, retains source locations and lists unmatched rows. Duplicate join keys are held for clarification.

The same CLI handles exact statistics over a JSON numeric array and finite distributions or linear systems from structured source data. `Generate a function from 「{"specification":{"name":"step","parameters":["x"],"expression":"x * 2 + 1"}}」.` generates a function with a bounded expression. `Evaluate the function judgment-1 with 「{"arguments":{"x":3}}」.` refers to that result. The C runtime reads and evaluates this subset of Python syntax locally. Generation reports verification as pending. Verification tests only the specified cases.

Historical compatibility remains in progress. The default finite code grammar evaluates signed magnitudes up to 544 bits (including 80-digit literals and their pairwise products), typed collections, bounded statements, and function verification. Earlier saved conversations retain their recorded evaluation grammar.


## Sources, documents and scientific models

`Search Wikipedia for Earth.` and `Open candidate 1.` use separate authorized requests. A candidate receipt does not contain article text. On the Wikipedia route the second request retrieves a bounded introduction. Each candidate list shows its `web-receipt-N` ID; use `Open candidate 2 from web-receipt-N.` or `web-receipt-Nの候補2を開いて。` to choose from that saved list after a later search or session restart. Without an ID, candidate selection uses the latest list. Use `--state FILE --allow-web en.wikipedia.org` for this example. Typed Crossref and Europe PMC metadata requests use the same per-host acquisition boundary and return candidates when the service is reachable. Dated news requests reuse recent authorized listings or discover same-host RSS/Atom links from an allowed site root, then retrieve article bodies separately. An article's publication timestamp determines its Japan date; a timestamp from the selected feed is retained with its listing action ID when the article has no date.

Repeat `--document FILE` to register up to eight documents with individual evidence IDs. On Windows an XLSX input may use `--document-sheet NAME` and is projected into the shared table operations with worksheet coordinates. A text-layer PDF may use `--document-page N` and provides its page number and source digest. Use `Find "term" in the document.` for exact source ranges. A scan can use the optional OCR reader described below. Unsupported PDF layouts, encrypted inputs and unsupported formula cells return a bounded refusal.

Optional Windows x64 PDF support requires the file `runtimes/win-x64/native/pdfium.dll` from NuGet `bblanchon.PDFium.Win32` version `160.0.8165` alongside the executable. The binary digest is `31d249b8535dd5f351ae7f4b714dc4bb1d76b6069b321a309bc99271dd65f566`. The application does not download the dependency and checks the pinned file before a bounded worker loads it. XLSX uses Windows system libraries.

`Classify the complex matrix in`, `Calculate the spectral probability from`, and `Apply the scientific model in` select pure C operations on a referenced structured document. Scientific outputs retain exact terms, declared assumptions, and applicable unit evidence. The finite code grammar supports generation and verification of typed expressions or supported statement sequences without a Python runtime.

## Exact result reuse, planning, images and WASM

`1/3 + 1/3. Then multiply the result by 3.` uses the exact previously accepted value. Name an earlier judgment or select a typed scalar with `Multiply the result at 「/結果/平均」 by 6.` when the prior result is a descriptive statistics result.

`Plan work 「{"工程":[{"識別":"a","所要分":10}],"期限分":20,"人数":1}」` checks a bounded plan. `Revise work plan 「{"期限分":8}」` applies an update to the previous plan. `Compare options` uses a definition with explicit candidates, prerequisites and ordered criteria.

`Draw image 「{"幅":8,"高さ":6,"背景":"#112233ff","図形":[]}」` produces a PNG. `Edit image evidence-1 with 「{"x":1,"y":1,"幅":3,"高さ":2,"色":"#ff0000ff"}」` fills a rectangle on a registered PNG or a JPEG on Windows or on POSIX builds with libjpeg. `Chart CSV evidence-1 with 「{"群列":"region","値列":"score","題名":"Scores"}」` creates an SVG of group means.

`Inspect wasm evidence-1` and `Run wasm evidence-1` use a registered `.wasm` file. The bounded C interpreter has virtual input, output and declared files. Execution observes guest exits and traps. `Compile CSV to WASM evidence-1 with 「{"群列":"region","実行":true}」` runs a grouped count. Omit `実行` to generate a module, then run the result in the same conversation to reconstruct and verify its input from the saved source.

`Save judgment-N.` writes an accepted PNG, SVG, WASM or CSV artifact only when the session has `--state FILE` and either `--effect-outbox DIR` or an exact `--effect-file PATH` grant. The effect receipt gives the byte count and SHA-256. Artifacts in judgment records are bounded to 4096 bytes. Local binary attachments must fit the smaller document record limit.

## 会話で試す

Windowsで今日のニュースを聞くには、`build\minidora.exe --state news.jsonl --allow-web news.web.nhk --news-feed https://news.web.nhk/n-data/conf/na/rss/cat0.xml` を起動し、`今日のニュースは？` と入力します。標準RSS/Atomリンクを公開している許可ホストは、`--news-feed` を省略してホームページから一覧を探せます。フィードと記事は許可ホスト内で取得し、掲載日時、根拠範囲、出典URLを保持します。同じ会話を開き直し、`記事1を選んで` と入力すると、保存した記事を参照できます。

日常会話では活動の対象と肯否、相談の話題と焦点を保存します。たとえば仕事の相談を始め、何について困っているかを短く答えた後、同じ `--actor`、`--case`、`--state` で続きを話せます。会話履歴は `--history own`、特定の結果は `--result judgment-N` で確認できます。訂正対象は同じ会話の直近判断として文脈参照でき、置換先は判断IDで指定できます。コアは保存した元依頼と根拠を使って影響箇所を再評価します。

## Conversation history and profiles

`--state FILE --case parent --fork-case child --fork-state NEWFILE --at-result judgment-3` starts a branch at a confirmed result. Open the new file with `--case child`. Use `--history own`, `--history inherited` or `--branch-info` to inspect it. Within a conversation, a correction can refer to the latest judgment and select an explicit judgment ID as its replacement. The core reuses the saved original request and evidence to reevaluate the affected result. File and web grants belong to the current session.

Start with `--profiles EXISTING_DIRECTORY --document FILE`. In the chat, `/profile save review find "deadline"` saves the current document snapshot and search task for this actor. Select it using `/profile use review`, run it using `/profile run`, then leave the profile using `/profile off`. Profile resource limits apply together with the grants supplied at startup.

## News and source reuse

On Windows or a Linux build with HTTPS enabled, start with `--state news.jsonl --allow-web news.web.nhk --news-feed https://news.web.nhk/n-data/conf/na/rss/cat0.xml` and ask `今日のニュースは？`. For a host whose homepage publishes a standard RSS/Atom alternate link, a news request can discover the listing without `--news-feed`; that option pins a listing explicitly. Every listing and article must match an authorized host. The reader uses an article's publication time when present, otherwise the timestamp on the exact selected listing when available, retained with its listing action ID. Each news request shares a total budget of up to 2,000,000 bytes, with at most 1,500,000 bytes per news response. Use `--web-max-bytes N` to lower the budget. An acquisition above its limit remains unresolved. `Open candidate 4.` resumes a saved listing. The journal preserves the bounded original entity and its SHA-256 for later citation.

## Retrying a request

Pass `--state chat.jsonl --input-id task-27 --input-version 1` to submit one line with an identity you can reuse across restarts. Repeating the same ID, version and content returns the recorded response. Use `--lookup-input task-27 --input-version 1` to retrieve it without submitting any input or granting file or network access; an unknown ID/version pair returns JSON `null`. An ID belongs to its actor and case. To submit only if the case is still at a known turn, add `--expected-turn N`. A keyed request that runs WebAssembly can use `--allow-wasm-execution` for that submission; lookup-only requests do not accept execution permission. A recorded conflict or interrupted request stays visible when queried. Start a new request with a distinct ID when you intend a second action.

## Comparing documents and correcting functions

Attach two text documents using `--document FILE` twice and ask `添付資料の会場と開始を比較して`. The result cites each explicit field with the source line and byte range. Missing values and conflicting values are shown separately.

For a function whose integer boundary disagrees with supplied examples, send a one-line JSON document after `Repair function:` or `コードを修正して:`. Give the original function as a string and include the expected result at the threshold and on both sides. For example:

```text
Repair function: {"source":"def fee(x):\n    if x > 10:\n        return 5\n    return 0\n","tests":[{"arguments":{"x":9},"expected":0},{"arguments":{"x":10},"expected":5},{"arguments":{"x":11},"expected":5}]}
```

The finite evaluator returns a proposed source edit and the results before and after the change. It holds the request if the evidence cannot identify a single edit. The original source stays available in the conversation.

## Local OCR and speech on Windows

For image or scanned-PDF text use `--ocr-assets ABSOLUTE_DIR --document FILE`; select a PDF page with `--document-page N`. The result records text ranges, the original file digest, page and pixel rectangles. OCR accepts PNG/JPEG or a rendered PDF page within the reader's limits. PDF rendering also needs the pinned PDFium DLL described above. Place the 33 Windows x64 DLLs from Tesseract 5.5.3.20260724 in `bin/` under the OCR directory and the Japanese legacy recognition model in `tessdata/jpn.traineddata`. The model SHA-256 is `6f416b902d129d8cc28e99c33244034b1cf52549e8560f6320b06d317852159a`. [Japanese model at the pinned tessdata revision](https://github.com/tesseract-ocr/tessdata/blob/590567f20dc044f6948a8e2c61afc714c360ad0e/jpn.traineddata)

`--asr-assets DIRECTORY --listen FILE.wav --state chat.jsonl` submits one local Japanese utterance, then accepts typed follow-ups. Supply the Windows decoder, two configuration files and four model files in their original layout. The local decoder verifies their digests. Input is mono 16 kHz signed 16-bit PCM, up to ten seconds. The journal records the recognition model, waveform digest, frame range and transcript. [Pinned Julius dictation kit](https://github.com/julius-speech/dictation-kit/tree/1ceb4dec245ef482918ca33c55c71d383dce145e)

To render a confirmed answer, redirect the WAV byte stream to a file. For example, in Windows Command Prompt run `build\minidora.exe --state chat.jsonl --speak-result last --trace > answer.wav`. An explicit result such as `judgment-3` also works. This renderer uses a local Microsoft desktop voice for the selected output language (`ja` or `en`) and returns mono 48 kHz 16-bit audio. The trace on standard error identifies the source result, voice, text digest and WAV digest.

The normal CLI runs without an external language model. See the [repository license](../LICENSE), [C data notices](NOTICE), and [bundled language data](data/language/README.md).

日本語の入力にも対応しています。たとえば `「先生が本を読んだら、学生は手紙を書く。」を英語に翻訳して` を通常のCLIで試せます。


## Document collections

With a pinned PDF reader, register a PDF with `--document report.pdf --document-page all` to read all pages within the attachment budget. On Windows, scanned pages can use the pinned `--ocr-assets` directory. Each PDF has one evidence ID and original file digest. Citations identify the page. OCR evidence includes line coordinates. Use `Find "term" in the attached documents.` to locate matches across the registered pages and text attachments.

Register each desired XLSX worksheet with `--document book.xlsx --document-sheet SHEET` or add CSV files with `--document`. Use `Group the CSV in the attached tables by "group" and summarize "value".` to aggregate compatible columns across the attached tables. The result records each member's source and original positions.

## Binary input and science choices

Register a WASM module and binary standard input using `--document echo.wasm --document input.bin`. Each attachment can carry up to 65,536 bytes. If the input was registered as `evidence-2`, enter `Run wasm evidence-1 with 「{"標準入力資料":"evidence-2","出力記録":"stdout"}」`. With `--state run.jsonl`, reopen the saved case and use `--read-binary-result last` to retrieve the exact retained bytes. Select one output using `stdout`, `stderr`, or a declared virtual filename. Binary inputs and retained outputs carry byte counts and SHA-256 digests, while large streams are previewed in ordinary text and JSONL results. The finite interpreter keeps the virtual I/O restrictions and the existing inline artifact limit.

`Solve the scientific choices in “For a memoryless waiting time, the probability in the next 1 hour is 25%. What is the probability in the next 2 hours? A) 5% B) 43.75% C) 75%”.` uses the exact result of a supported model to select a unique labeled choice. The result cites the choice span and the calculation. Missing model assumptions and conflicting exact choices leave the decision unresolved.


## Charts from attached tables

Use `Chart the attached tables by "group" using "value".` after attaching compatible CSV files or XLSX sheets. The chart groups rows and computes their exact means. Add `as values` to require one nonmissing value per group. `Filter the chart where "quarter" is "Q2".` uses the same source tables and replaces their row filter. An SVG retained in a session can be retrieved with `--read-binary-result JUDGMENT_ID`, and `Save JUDGMENT_ID.` writes it when an outbox or exact-file grant is present.

## Short notice translation

`Translate into Japanese: The library opens.` takes the ordinary translation path. Short notices in Japanese, English and Spanish can cite a registered document with `Translate notice evidence-1 from Japanese into English.` Then `Make that translation plain.` keeps the original source and term positions. Unsupported wording remains unresolved.

## Long text and reported ranges

Attach UTF-8 plain text files with `--document`. A long attachment is retained with its byte count and SHA-256. Search keeps original byte positions. Compare a named issuer and metric across annual guidance reports with `Compare the earliest and latest guidance from "Northwind" on "capital expenditure" for "2026" rounded to the nearest whole percent.` The result records the dates and source ranges and gives the exact percentage changes at both ends. It requires comparable, dated observations and a defined starting value.

## Composed results and candidate updates

`13 * 17; 8 + 20; Save all results.` exports both confirmed results to one UTF-8 file if an outbox or exact-file grant is present. A partial answer or missing permission prevents the export. The journal records the result and its export receipt.

When revising a prior candidate comparison, an attached source can supply a named candidate's field. The revision requires a unique matching candidate and compatible field value. The resulting decision identifies the source and its original byte positions.



## Assessing evidence for choices

Use `Assess the choices in "Which statement is true? A) Luma is a planet. B) Luma is a moon.".` with attached source documents. Add source material to the saved case and use `Recheck the choices.` The choice record retains the original question and records support and refutation with original byte ranges. A choice is adopted when it is supported, its alternatives are refuted, and the evidence has no conflict.

`Research the choices in "..."` explicitly requests public evidence. With a saved case and an authorized host, an unresolved question with a usable search subject can use the existing public source catalog and recheck the same choices. The report may hold when there is missing or conflicting evidence.

## Goals with typed values and document reads

The existing `evaluate goal {...}` and `resume goal {...}` entrances support typed text, truth values, exact numbers and quantities. Exact arithmetic preserves a quantity's unit, permits addition or subtraction only between matching units, and permits multiplication or division by a unitless value. A goal rule can compare or concatenate values, read a JSON pointer from approved conversation material, or select an available branch. The recorded result identifies scope, dependencies, action progress and resource limits.

## Explanations from registered rules

`Possible explanations for "Luma is a planet".` uses confirmed observations and registered rules in the same case. It lists grounded possibilities separately and leaves their premises unconfirmed. Rules with an unbound premise are counted without inventing a binding.



## Following relationships across sources

Attach materials to a case and use `Assess the choices in "What follows from Alpha? A) Engine B) Stone.".`
MiniDora evaluates supported relations and paths using the same rules as other case judgments. It cites the material for each premise. In a relation lookup it can choose the sole supported option and keep the other options unconfirmed. Competing supported options are held for more evidence. Use `Recheck the choices.` after adding or cancelling a source. Statement truth questions retain their support and refutation requirements.



## Relating explicitly identified documents

Attach the named text files to the same conversation. In each file, declare the identity system, point in time, applicability conditions and the identifier of each local name before the claims. A document can contain a stated condition for another claim. For example, `資料「観測」と「規則」を結び付けて、資料「規則」の「装置Bは稼働する」かどうか説明して` selects `観測.txt` and `規則.txt` and reads the name 装置B in `規則.txt`.

The evaluation combines matching identifiers only within the same declared scope. Source statement and declaration byte ranges are kept separately. It can return support, refutation, a conflict or insufficient evidence. The result applies to the selected documents and does not grant external action permission.



## Corroborating choices with direct sources

Attach materials with their source names or use `--source URI` to supply an attribution. Use `Corroborate the choices in "Which statement is true? A) Alpha uses an engine. B) Alpha uses a stone.".` The evaluator matches the relation, both roles and the statement polarity. Complete statements require at least two distinct source attributions. A relation lookup with a missing endpoint can be supported by one appropriate source. Similar support for multiple choices remains unresolved.

The result records the source count and the original byte ranges of up to three corroborating statements per choice. Copies registered under one attribution count once. Equivalent HTTPS host spellings, default ports and fragments belong to the same citation. `Recheck the choices.` uses the original question and updated case materials.



## Evaluating compound statements in scoped documents

The same named-document request accepts finite statements connected by conjunction, disjunction, scoped negation and a conditional. Parentheses define grouping when operators are mixed. A statement with alternatives remains a statement about the alternatives. A conclusion that follows in every explicit case can cite the premises used across those cases. Temporary assumptions used to check a conditional stay within that evaluation.

Results preserve the supporting and refuting source ranges independently. The scope declarations and all term roles still apply to the entire request.



## Evaluating one selected text document

Attach `手順.txt` and ask `資料「手順」をもとに、装置Aが稼働するかどうか説明して`. The single-document request recognizes named subjects within that document, so ordinary statements do not require identity declarations. Both direct evidence and conditional derivations report the original byte ranges. An explicit date in a statement stays part of the statement's scope.

A single-document result uses the selected attachment and preserves its source identity. Multiple documents can be connected through the declared-identity request described above.



## Assessing registered documents individually

Ask `登録資料から装置Aが稼働するかどうか説明して` to obtain a separate verdict for each of up to eight text attachments in the current conversation topic. Each verdict records its document and original evidence. `この資料から「装置Aは稼働する」を検討して` resolves to the attachment when exactly one eligible text document is present.

Plain text attachments can supply bounded quantified statements. For example, `すべての装置は有効である` and `装置Aは装置である` in the same source support `装置Aは有効である`. A class rule alone does not establish that a particular subject belongs to that class.



## Exact polynomial algebra

Examples of ordinary requests:

- `評価 2*x^2-3*x+1 代入 x=2`
- `simplify (x+1)*(x-1)`
- `微分 x^3+2*x 変数 x`
- `積分 x^2 変数 x`
- `一次方程式 2*x+1=0 を解いて`
- `solve-quadratic x^2-3*x+2=0`

The C17 algebra evaluator uses exact rational coefficients. Results keep the applied values, normalized terms, operation, and relevant verification data. In the same conversation, `詳しく説明して` can re-evaluate the immediately preceding algebra operation from its saved input and display the supporting details. Unsupported forms and exhausted processing limits return an explicit status.



## Direct exact analysis

`連立方程式 [[2,1],[1,-1]] = [5,1]` solves the system with exact coefficients and shows its verification. `expected-value [0,4] weights [3,1]` returns expectation and variance. Direct requests can also normalize a weight array or evaluate membership in an event. Array numbers and quoted constant expressions use exact arithmetic.

Input grammar `0.1.0-dev.C70.r126` also routes bounded equation lists under `連立方程式:` or `linear system:` through that same exact solver, including a single equation. Earlier saved input grammar revisions retain their two-equation minimum.

Input grammar `0.1.0-dev.C70.r127` uses the shared bilingual sentence grammar to recognize lexically framed direct science directives, including their polarity. Earlier saved input grammar revisions keep their prior request-intent rules.
Input grammar `0.1.0-dev.C70.r129` uses the shared bilingual grammar for direct Japanese request inflections and quantity wh-questions before existing science-model resolution. Earlier saved input grammar revisions retain their previous question-intent rules.

Input grammar `0.1.0-dev.C70.r130` permits a direct science question or request to follow declarative context through the shared bilingual sentence parser. Earlier saved input grammar revisions retain their previous question-intent parsing.

After an in-topic distribution with specified values, `前回の分布で、値が4になる確率を求めて` uses the saved values and weights, with a dependency on that judgment. `詳しく説明して` recalculates a direct report from the saved input.



## Explicit document premises

`全資料から「稼働(装置A)」を検討して` considers every eligible plain-text attachment in the current topic together. Name selected attachments as `資料「規則」と資料「観測」から「稼働(装置A)」を検討して`. Compatible names can refer to the same term within that one assessment. Pronouns are resolved within each source. An unreadable selected clause stops the combined result. Attachments declaring an identity system use the separate declared-identity request.

The report includes the selected input digests and original evidence positions. When an explicit rule could explain the claim and its premise remains unresolved, the report can point to that rule for confirmation. `文章にして`, `箇条書きにして`, and `引用形式にして` preserve the recorded document assessment when changing its presentation.


## Larger exact math results

For an exact calculation whose output would exceed the normal decision record,
the response includes a SHA-256 and a reference to the complete local report.
Use `minidora --state FILE --read-binary-result JUDGMENT_ID > result.jsonl`
to retrieve the data. The first line identifies the operation and judgment.
The second line contains the exact result, the complete verification, and the
source reference. For a recorded finite distribution with outcomes, a follow-up
can select a new event over the same outcomes and weights. A detailed
explanation points to the original saved report.


## Propositions without arguments

Plain-text premise scopes accept a proposition with an empty argument list
such as `Q()`. A bare ASCII identifier such as `Q` denotes the same
proposition when the clause does not supply an implied subject for it.
For example, attach `P。PならばQ。` and ask
`資料「手順」から「Q()」を検討して`. Arguments distinguish `Q(A)` from
`Q()`. Evaluation retains the selected premises, time and evidence.


## Reported statements in plain documents

A selected plain document can support a claim about who said or believed
something. For example, attach `作業者は「装置Aは有効である」と述べた。`
and ask `この資料から「作業者は『装置Aは有効である』と述べた」を検討して`.
The result uses the speaker, kind of statement, time and quoted proposition.
The claim inside a quotation needs its own evidence before it can be adopted.


## Exact statistics by table group

`json-table-group-statistics "region" "sales" from the attached document`
groups a JSON table by a named column and computes exact statistics from
another column. The input has unique string headers in `columns` and
rectangular arrays of strings in `rows`. An inline table may follow the same
command with a colon. The report keeps the JSON source hash and byte positions
of the original headers and cells.

`Which group has the highest mean?` uses the previous CSV or JSON group
summary in the current topic. It compares exact means in the same units and
returns all tied keys in source order with their evidence.


## Join two JSON tables by key

Attach an object containing the two string tables in `left` and `right`, then
ask `json-table-inner-join "id" "record_id" from the attached document`.
You can also paste the object on the same line after
`json-table-inner-join "id" "record_id":`. Both tables use the `columns` and
`rows` schema above. Each key must appear at most once on its side. Matched
rows follow left-table order. The report gives the unmatched keys on each
side and the original byte ranges and SHA-256 for both input tables and the
reported cells. Ask for more detail to see the basis of the previous join.

When the proof exceeds the standard decision size, retrieve the complete
one-line UTF-8 report with `--state FILE --read-binary-result JUDGMENT_ID`.
The decision contains its SHA-256 and size. Input and result admission apply
separate resource limits.


## Two variables in document reasoning

A selected document can contain a rule such as
`すべてのxについて（すべてのyについて（接続(x,y)ならば許可(x,y)））`.
With a premise such as `接続(装置A,装置B)`, ask
`資料「手順」をもとに、許可(装置A,装置B)かどうか説明して`.
Source ranges identify the rule and the matching premises.

A question may nest existential and universal quantifiers. Their order
matters. Asking whether everyone is connected to someone differs from asking
whether there is one person to whom everyone is connected. A counterexample
requires explicit evidence. A missing premise leaves the result undetermined.


## Deeper quantified questions

A question about selected documents can nest up to eight variable bindings.
Source statements support up to two nested bindings. The existing proof
checks select witnesses within the scope in which they are valid. A typed
stop reports a resource limit when a question exceeds its allowed depth or
proof budget.

Text answers also report when part of the source could not be interpreted.
They retain the verdict and original ranges used to support or refute it.


## Present a document assessment in the same request

Add `、箇条書きにして` or `、引用形式にして` after a request for a
document assessment. The format applies to the assessment and its source
proof. A follow-up request for JSON can return the full structured assessment.

`Use documents "Observations" and "Rules" to assess "Ready(DeviceA)"`
evaluates only the named documents and gives a result for each. Explicitly
selecting documents as premises still combines only those selected premises.


## See the derivation of a formal document assessment

For explicitly selected formal premises, append `。表で。手順も説明して。`
to the assessment request. The table shows the proof steps, their actual
dependencies, and the locations of document premises. When support and
refutation both exist, their roots appear separately. An unresolved
assessment has neither root.

A subsequent request for a table, steps, or JSON uses the recorded assessment.
When a derivation exceeds the record limits, the verdict states that a complete
trace could not be presented.


## Apply a character limit to a document assessment

Append `、500文字以内で` or `, within 500 characters` to a document
assessment request. Limits from 100 through 24,000 characters use the
complete rendered answer, including punctuation, line breaks and format
markers. If the complete answer does not fit, the assessment asks for a
larger limit without adopting a shortened answer. The assessment records
the effective display language for replay. Structured requests can put
`言語` in `表示`; the structured default is `ja`.


## Compare rows by an exact string key

With two CSV documents attached, use
`Compare CSV in evidence-1 with evidence-2 on "id".` Substitute the
attachment IDs for your left and right tables. Use `Compare JSON tables`
for JSON string tables, or `json-table-compare "id": {"left":...,"right":...}`
with both tables in one JSON value.

Column order must agree and the key must be unique on each side. Changes
follow the left row and column order. Rows present only on the right follow
in their original order. The report records both source ranges and digests.
`Return only the changes as JSON.` uses the saved comparison.


## Compare JSON structures

Use `json-compare: {"left":...,"right":...}` or attach a JSON file with
these two properties and ask `json-compare from attached document`.
The comparison follows decoded object keys and array indices. It compares
paired numbers exactly and records UTF-8 source ranges for added, removed
and changed values. A missing property and a property containing JSON null
have distinct results. `Return only the changes as JSON.` projects the
saved differences.


## Attach large text documents

`--document FILE` accepts recognized plain-text formats such as JSON and
CSV up to 256,000 bytes. Attachments retain their original bytes and digest
when the conversation is reopened. JSON structure and table comparisons
can use a complete attached pair up to that input limit. Each operation
applies its own structure and result limits.


## Explain a document judgment

Ordinary document judgments show the original passages used in a
derivation, the resulting steps, and the original passages left unread
or excluded. JSON presentation retains document hashes and half-open UTF-8
byte ranges. Follow-up presentation uses the saved judgment. Each document
in an independent comparison keeps its own evidence. When the explanation
exceeds the result limit, the response retains the judgment and reports
the explanation limit.


## Analyze a JSON document

Use `json-object-project ["name","metrics"] from attached document`
to select fields from a root object in the requested order. The projected
JSON preserves the source values' exact spelling and maps each field
back to its source key and value ranges.

Use `json-statistics "/metrics/scores" from attached document` to
summarize a numeric array with exact rational arithmetic. Use `""`
for a root array. Both operations accept an inline JSON document after
a colon or an explicit registered document. The results carry the source
hash and UTF-8 byte ranges. When a result is too large to display inline,
read the sealed report with `--read-binary-result ID`.


## Query a JSON string table

A JSON string table has `columns` containing unique string names and
`rows` containing equally sized arrays of strings. Attach the table
or place it after a colon on the same input line. For example, add
`from attached document` to any of these requests.

- `json-table-select "Name"` returns the values in one column.
- `json-table-project ["Name","Status"]` selects columns in that order.
- `json-table-filter "Status" equals "open"` uses exact decoded text.
- `json-table-sort "Rank" ascending` uses stable text order.
- `json-table-count-by "Status"` counts groups in first-seen order.

Judgments include the original byte ranges of selected columns and cells.
With a saved conversation, large reports can be read with
`--read-binary-result ID`. Use `json-table-to-csv from previous result`
to convert a completed projection, filter or sort. CSV conversion preserves
strings and holds results with spreadsheet formula prefixes. Attach the
CSV bytes again with a `.csv` name to use them in table operations. UTF-8
cell data, including a leading U+FEFF in a quoted field, is preserved.
Use the conversion's judgment ID as the CSV input to a later table,
comparison, group, join or chart request in the same conversation.
Individual operations still enforce their own result-size limits.


## Reopen a document derivation

Large document judgments bind the derivation and unused source passages
to a sealed report in the conversation. Text, formal proof tables, steps,
and JSON follow-ups use that report. With a saved conversation,
`--read-binary-result ID` returns the original report for its judgment.
An explicit display limit applies to the complete rendered response.
Proof generation and stored report size also have their own limits.

### Independent evidence for choice questions

Use `Corroborate the choices in the document.` on an attached choice question. Attach attributed plain-text evidence with `--document FILE --source URI`; the optional `--source-confidence NUMBER` is your assessment of that source. It accepts a value from 0 to 1 with up to six decimal places. When omitted, the source uses nominal weight 1. Attribution and confidence are saved with the document in the conversation. A value of zero contributes no points. Independent matching sources remain countable. Confidence applies to the local attachment.

Direct support compares the terms in each corresponding role. The judgment includes independent source references and the support score for each candidate. Conflicting complete evidence, inadequate support, and close scores stay unresolved.

Japanese role labels use consecutive kanji, kana, and alphanumeric components when evaluating partial support. Numeric components must agree in both labels. The reported source positions address the original bytes.

### Sum rows using a field from an attached document

Ask `Sum "amount" across the attached CSV where "category" equals field "target" in the attached document.` Attach a text document with a field such as `target: east` and attach the CSV files. Use `XLSX` for registered worksheets or `tables` to include both. Each selected table contributes rows whose decoded column value matches the document field exactly. If the field is unresolved, the result identifies the independent total across all rows. The result includes input references, row counts and an exact total when numeric cells are present.

### Find original lines across attached documents

Ask `Find lines containing "registration fee" in the attached documents.` The answer records the matching source lines, their UTF-8 byte ranges and the source SHA-256. For a registered PDF page it gives the page number and locates each line in the retained text. Each original can display up to four matching lines of at most 2,048 UTF-8 bytes each. Longer lines still count toward matches. Read gaps are reported separately. With `--state FILE` and either `--effect-outbox DIR` or `--effect-file PATH`, use `Save judgment-N.` to save the adopted result.

### Save an adopted response as WAV

On Windows, use a compatible installed speech voice. With `--state FILE` and either `--effect-outbox DIR` or `--effect-file PATH`, ask `Save judgment-N as WAV.` For a recorded Japanese follow-up, use the same session and the existing `--asr-assets DIR --listen WAV` input with `前の回答を音声ファイルにして。` The result identifies the spoken response and records a 48 kHz, 16-bit mono PCM WAV of up to 15 seconds. Local output requires the explicit effect grant. A recovered session checks recorded bytes without synthesizing or sending them again.

### Interactive voice input on Windows

Start the CLI with `--asr-assets DIR` to enable `/listen WAV_PATH` for a local WAV and `/record [seconds]` for a 1–10 second recording from the default microphone (5 seconds by default). The captured buffer stays in memory until `/record send` submits it through the existing voice-recognition and conversation path or `/record off` discards it.

### Scientific choices with incomplete premises

Load the bundled local knowledge pack with `--knowledge data/knowledge`. For supported scientific models, a question can retain its observed values and conditions needed to compute a choice. Conditional candidates remain distinct from an adopted result. Exact expression comparison can distinguish a constant from a variable-dependent option within the supported polynomial and monomial-denominator scope.

### Acquire and calculate in one request

Use `--multiline` to submit a UTF-8 bullet list through standard input. A source acquisition, JSON Pointer selection, and exact calculation can share one request. The selected result retains the document ID, source URL, digest, and original byte position. HTTPS acquisition uses the selected host grant, the public-peer check, and the data budget. A failed acquisition holds its dependent parts while independent work can complete. Reading saved history does not repeat acquisition. The ordinary output size limit still applies to exports.

### Retry-After observations and list output

HTTP 429 and responses carrying Retry-After with HTTP 503 retain a typed observation in the acquisition receipt. Pending deadlines defer acquisition from the same currently authorized host in the same conversation. A deferral names the earlier receipt and uses no network operation. An explicit authorized request can acquire again after the deadline. Other authorized hosts and independent local work use their existing paths. A final save-all instruction in a multiline bullet list uses the same permission, completion and size checks as other compound requests.

### Continuing a direct acquisition

`Fetch URL1 URL2` acquires public HTTPS sources in order. `--web-max-starts N` bounds new acquisitions started by each request, including any source steps it starts. After a verified acquisition, a new request such as `前回の取得で未接続の次のURLを取得して` continues the first pending source in the same conversation with the current host grant and budget. It advances once on verified receipt. An unknown outcome or a failed acquisition stops the sequence. The decision retains the original plan and the preceding judgment.

### Bounded HTTPS redirection

Public HTTPS acquisition can follow 301, 302, 303, 307 and 308 within the same deadline and start budget. All web work spawned by one session request, including source discovery and article retrieval, shares a 10-second monotonic deadline. No later network request starts after that deadline; source-dependent work stays unresolved while independent local work can continue. Each redirect target requires its own current host grant and public TLS endpoint. The overall limit is five attempted requests. Receipts retain the ordered attempted URLs and HTTP status when redirection occurs. Sources are cited by their final observed URL. An unapproved destination, cycle or exhausted budget stops the acquisition. Reopening a saved receipt does not issue another request.

### Recorded redirect waits

When a prior 429 or 503 in the same conversation prevents a currently granted redirect target from being requested, the receipt identifies the prior receipt and records the target, evaluation time and deadline when known. The attempted path ends at the observed redirect. A Retry-After on the 3xx response itself applies to that redirect. Reopening a receipt or repeating its input ID does not contact either source. Use a new request with current grants to acquire after the deadline.

### Comparing fields in two attachments

Attach two documents and ask `Compare the attached documents.` to compare labeled fields found in their text. Labels are considered in first appearance order, starting with the first document. The result distinguishes equal values, changes, one-sided values and unresolved evidence. Each observation links to its document and byte range. Up to 16 distinct labels can be discovered. If there are more, specify the fields to compare. Large comparisons retain the complete findings as a digest-bound JSONL result, which can be read with `--read-binary-result judgment-N` or viewed as text with `--result judgment-N`.

Where a pinned PDF reader is available, a PDF attachment uses its available pages in order. Use `--document-page N` to select just one page. The comparison counts a whole PDF as one source and gives the page, retained evidence ID and UTF-8 byte range for each cited passage. Unreadable pages and pages with only OCR make field comparisons unresolved. Previously recorded results can be reopened without reading the original PDF. PDF acquisition is unavailable in builds without that reader. Each PDF can retain up to 64 pages with a shared 256,000-byte budget for extracted UTF-8 text.

Full-PDF attachment accepts source snapshots of up to 256,000 bytes. A confirmed invalid or encrypted PDF or a PDF over the page-count limit is recorded with its source digest and why it is unreadable. In a field comparison with a readable document, that document's observations remain available and the comparison is unresolved. Explicit page selection requires a readable selected page. File access, unretained oversized input, adapter availability and execution budget failures are reported at attachment time.

A standalone field comparison counts all explicit observations across both sources. Each source and field retains up to 16 values and 16 unresolved line positions independently. The first contradictory value is retained even when it occurs after the first 16 values. For large comparisons, the complete report uses the same digest-checked result and remains accessible through `--result` and `--read-binary-result` after restarting. An unresolved line longer than 2,048 bytes is shown with its exact location.

When a bounded web acquisition produces a receipt longer than 8,192 bytes, the journal stores it in verified fragments alongside any retained entity. The CLI continues to return the complete receipt as one logical result. Reopening or repeating the same input ID verifies and reuses the saved receipt without another request. The recorded route, response and waiting information remain available.

Compound requests retain large field comparisons with the same evidence as a standalone comparison. Each report is bound to its own part judgment. Use `--read-binary-result` with that full judgment ID to retrieve the exact report, including after reopening the session. The parent ID selects a report only when exactly one part has a current report. Individual results still appear together in the ordinary answer.

### PDF text on Linux x86-64

The Linux x86-64 build with glibc 2.34 or later can read the text layer of a PDF
using the same PDFium 160.0.8165 page reader as Windows. The optional engine
loads only in the bounded MiniDora PDF worker. Use the ordinary `--document`,
`--document-page N` and `--document-page all` options. Text-layer support does
not include OCR on Linux. Sessions that already contain extracted evidence can
be reopened without the PDF engine or the original file.

Download `pdfium-linux-x64.tgz` for the fixed `chromium/8165` release. Verify the
archive before extracting `lib/libpdfium.so` and keep the accompanying licenses.
Place `libpdfium.so` beside the executable. The worker validates its size and
SHA-256 before opening it. Use the normal `sh build.sh` to create `build/`.

```sh
curl -fLO https://github.com/bblanchon/pdfium-binaries/releases/download/chromium/8165/pdfium-linux-x64.tgz
printf '%s  %s\n' ba7865e16c0271daab75256790be06c26272190afe6e2a70eae0bb39bb99089c pdfium-linux-x64.tgz | sha256sum -c -
mkdir -p build/pdfium-linux-x64
tar -xzf pdfium-linux-x64.tgz -C build/pdfium-linux-x64 LICENSE licenses lib/libpdfium.so
cp build/pdfium-linux-x64/lib/libpdfium.so build/libpdfium.so
```

### Saved PDF originals

A PDF attachment stores the original bytes and its selected page projections
in one evidence record. Searches and field comparisons use the selected pages
and report page numbers and byte ranges. Joining a conversation again uses the
saved projections without reopening the file. Older journals keep their original
page evidence IDs and can still be opened. Use the evidence ID reported when
registering a PDF to read its original bytes from the same actor and case.

```sh
minidora --state case.jsonl --read-document-original evidence-1 > original.pdf
```

This command reads a currently active attachment and returns its original bytes
on standard output. Recording a PDF with `--state` retains those bytes in the
local journal.

### Longer PDF page text

The selected pages share a 256,000-byte extracted UTF-8 budget per PDF. Search
and comparison read the complete retained page text and report byte ranges in
that text. If a whole-PDF attachment cannot retain a page within the remaining
budget, it records a page limit and can still use other pages that fit. An
explicit page selection must fit the budget. Original file size, OCR and inline
output limits apply independently.
