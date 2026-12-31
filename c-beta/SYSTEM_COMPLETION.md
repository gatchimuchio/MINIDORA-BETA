# C BETA — product completion contract and integrated construction ledger

Status: **IN PROGRESS / BETA_COMPLETE=false**. This is a functional
requirements audit, not a score-driven roadmap. It supersedes an ad hoc
practice of selecting isolated additions from benchmark failures, without
changing the owner's original requirements or the freeze boundary.

## Modular capability expansion (owner direction, 2026-12-24 JST)

Add reusable capability providers rapidly, rather than requiring a complete
global module design before construction. Where accumulated providers need
routing, ordering, reconciliation or selection, add a coordinating provider
while retaining the existing HDS decision boundary. Local module work must
not change frozen implementations, embed evaluation examples/answers or
alter official scoring.

Follow public evaluation task requirements to acquire missing capabilities;
measure with the official scorer at suitable intervals, not as an objective
in itself. The following are capability acquisition and measurement sources,
not separate product modes:

| Capability | Evaluation requirements |
| --- | --- |
| Meaning extraction, contextual question answering | CoQA, QuAC, SQuAD 2.0, DROP |
| Long context and memory | LongBench, LoCoMo |
| Request interpretation and constraints | IFEval, Multi-IF, COLLIE |
| Comparison, inference and consistency | MNLI, ANLI |
| Meaning transformation | CNN/DailyMail, XSum, WMT, FLORES-200 |
| Information acquisition and integration | HotpotQA, BrowseComp |
| Natural-language composition | WritingBench |
| External operation and feedback | BFCL |
| Transfer of the same capabilities to programming languages | HumanEval, MBPP |

These are reference requirements; listing them does not assert implementation
or official measurement. CoQA is the initial focus. Quantity combination
and enumeration extraction are shared reading/inference capabilities, not
benchmark-specific modes. Existing HDS, Japanese canonical coordinates and
the frozen source boundary remain unchanged.



### Source-role expansion — 2026-12-29 16:24 JST

The previous two commits were fast-forwarded to main after successful [C17 verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52464104667) (Windows 161/161, Linux and sanitizer valency 333/333 and dialogue 2279/2279) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52464104638). The configured-endpoint optional step was skipped. This candidate extends four existing registered providers (attachment/removal, evaluation/classification, institution/communication, journey/flow) with 32 independently defined lexical frames / 64 tense-specific rules and 92 new independent cases including ordinary entry, explicit negation, modal non-assertion, and contradictory evidence. Source roles and accepted proof remain separate from inferred consequences. No changes to the decision core, frozen versions, benchmark data or scorers. Native and live verification of this new candidate is pending; local checkout remains unavailable due to DNS. BETA_COMPLETE=false.

### Follow-up candidate — 2026-12-29 JST

Extend attachment and evaluation with 12 additional lexical frames (24 tense-specific definitions) and 37 independent test cases, including ordinary entry and exact role correction. The prior candidate `ecddedb` failed its ordinary-entry notification case on Windows, Linux and sanitizer CI: the returned span contained both recipient and notified content. Institution frames now participate in the existing source-bound correction and conflict checks. The original failing assertion is retained. No decision-core or scorer changes. This is a verification-branch candidate; native and live CI results are pending, not claimed passed. Local checkout was unavailable due to DNS resolution failure.

## 1. Requirement and scope

The owner requires free natural-language conversational responses and
document creation / editing from an ordinary chat entry, at practical
GPT-4-class usefulness as a reference, not an LLM replica or imitation
of a benchmark. C17, CPU, no pretrained neural model, no external LLM,
the existing HDS decision actor, and actual host WebRun where public
knowledge is needed are retained. The legacy C, Python and Rust trees
remain frozen. A list of passing regression cases is not completion.

A useful dialogue means that a request may introduce a new subject,
express several goals, use previous material, request a factual or
creative answer, change its mind, specify output conditions, and
receive a relevant, appropriately composed response. No benchmark
question or answer may become implementation material. Completion
requires integrated operation on independent task scenarios and the
owner's product requirement, rather than a count of recognized phrases.

## 2. Whole-system boundary

1. **Request compilation**: keep original input and separate controls,
   source payload, intended action, target, constraints, dependencies
   and any external effect. A plan is accepted, suspended or rejected
   through the decision boundary before executing a composite task.
2. **Meaning representation**: keep subjects, open concepts, roles,
   propositions, relations, temporal state, polarity, modality, context,
   and source ownership. Resolve references by observed identities.
3. **Information providers**: local knowledge, conversation, supplied
   documents, native computations and permitted public retrieval.
   Provide typed observations with provenance, not independent authority.
4. **Decision / control**: the existing HDS actor recognizes, closes or
   suspends requested coordinates. Coordinate providers must not replace
   it or convert unknown/conflicting results into confirmed assertions.
5. **Content plan**: assemble selected facts, reasoning, argument roles,
   hypothetical/fictional events and user requirements into answer or
   artifact units. Dependent steps require an accepted preceding result.
6. **Realization**: generate grammatical, relevant text in the requested
   language, tone, layout and purpose, retain semantic ownership and
   distinguish source claims, hypotheses, quotations and fictional text.
7. **Validation / commit**: verify actual constraints, provenance and
   artifact identity; update the intended state only on an accepted
   candidate. Keep independent progress, failures and incomplete work
   separately. Do not send private material to WebRun.

The modules below are components of this single product path, not
independent acceptance targets. The original HDS core is not remodeled
as a language model.

## 3. Functional coverage and remaining gaps

The following inventory covers the functional domains implied by the
product request. Each row remains OPEN until its whole-request
acceptance conditions are evidenced. Vocabulary and expression families
are examples rather than a finite set of benchmark prompts.

| ID | Domain and existing foundation | Remaining functional gaps / required integrated behavior | Closure evidence |
|---|---|---|---|
| R01 | Input normalization; `chat_text`, `chat_language`, `chat_semantic`, `chat_morph`, `chat_openverb`, vocabulary | The grammar is bounded: unseen phrasing, nested clauses, ordinary informal Japanese, ellipsis, mixed forms, coordination, idioms and ambiguity need open analysis rather than exact command phrases. Preserve raw spans, punctuation and user intent. | Independent varied formulations of equivalent tasks yield equivalent semantic requests, with ambiguity reported rather than discarded. |
| R02 | General action / request structure; legacy single-dispatch `chat_runtime`, `chat_request`, now `chat_task` | Replace first-match-as-whole-request behavior with a complete compositional plan across all capabilities. Current sequencing covers explicit connectors and bounded steps, not all implicit dependencies, branching, alternatives, constraints or nested task structures. | Multi-goal questions, conditional actions, preparation/retrieval/analysis/writing sequences, independent subgoals and failure propagation run through one ordinary entry. Each requested action is accounted for. |
| R03 | Meaning, subject identity, relation, polarity; `chat_concept`, `chat_converse`, `chat_meaning`, `chat_event`, `chat_sessionfact` | Bounded grammar and conversation graphs still lose context for unstated Japanese subjects, pronouns across topics/turns, quantifiers, negated/modally qualified events, temporal transitions, contradictions and multiple discourse participants. Need shared compositional meaning units instead of independent parse interpretations. | Novel names/subjects, changes of referent, opposing conditions, temporal state and corrections preserve meaning through follow-up, reasoning and generation. |
| R04 | Session state, memory and reference/draft ownership; `chat_runtime`, `chat_knowledge`, `chat_revision`, `chat_passage` | Bounded history, current focus, graph, named drafts, and session-local named/versioned references with per-owner read state. Need more general contextual lookup and cross-source discourse, robust invalidation of all dependent conclusions, and persistence only where authorized. | Long multi-turn work changes one subject or document without corrupting other objects; correction removes dependent conclusions; explicit forget, retrieval and state transitions verified. |
| R05 | Local knowledge; `chat_knowledge`, `chat_semantic`, `chat_passage` | Small seed database and limited relation extraction. Open vocabulary/entity linking, multi-property evidence, qualification, source time and incomplete source information need composition. Knowledge cannot be exhaustive, nor can a topic name alone authorize invented content. | New-topic questions use supplied/present knowledge or public sources; unsupported details remain unknown; source provenance and contradictions visible. |
| R06 | Public WebRun; `chat_web`, `chat_http`, `chat_retrieve`, `chat_ground`, `chat_synthesis` | Current provider/snippet retrieval is limited. Need general search planning, result/document selection, relevant full-text acquisition, extraction of more relation types, source reconciliation and time scope. Network failure must not become a factual answer. Confidential data must remain local. | Actual network and deterministic local-source controls cover new public topics, multiple sources, contradictory/partial results, freshness, failures, source-grounded documents and private-scope non-disclosure. |
| R07 | Reasoning; `chat_compute`, `chat_logic`, `chat_relation`, `chat_infer`, `chat_categorical`, `chat_deliberate`, `chat_goalplan`, `chat_discussion` | Finite operators are not general composition over arbitrary multi-step knowledge. Need typed intermediate conclusions, reusable derived relations with explicit premises, cross-domain calculation/retrieval/argument linking, alternatives and counterexamples. | Independently constructed multi-premise reasoning and calculation scenarios preserve assumptions, alternatives, qualifiers and evidence; conflicting or absent premises cause explicit partial/unknown outcomes. |
| R08 | Answer/content selection and dialogue intention; `chat_runtime`, `chat_surface`, `chat_textplan`, `chat_explain`, `chat_task` | Separate handlers may still give formulaic acknowledgments or extracts, omit an aspect, or echo input. Need shared content synthesis, purpose/audience sensitivity, clarification scoped to missing aspects, relevance and conversational continuation. Accepted result records currently cover direct lookup, calculation and grounded explanation, not every provider and operation. | Natural dialogue tasks include explanation, comparison, discussion, advice, feedback, correction, clarification and ordinary follow-up; answers address the goal rather than merely reflecting text. |
| R09 | Document and creative planning; `chat_compose`, `chat_docplan`, `chat_narrative`, `chat_scene`, `chat_request`, `chat_revision`, `chat_task` | User can supply or delegate structure; open-topic factual draft, previous accepted result and reference are connected by the new artifact plan. Still need productive planning for arbitrary purposes/genres and audiences, full long-form coherence, open fictional world/event arcs, substantive argument/abstraction, semantic edits beyond literal replacement. Generic headings alone do not establish genre completion. | Independent authorship tasks yield usable complete text, not copied source lists or placeholders: reports, letters, essays, proposals, explanatory and creative prose across unknown topics, source-based and fictional conditions. Multi-turn changes preserve the rest. |
| R10 | Surface realization; `chat_morph`, `chat_translate`, `chat_textplan`, `chat_surface`, `chat_task` | Current bilingual relation realization, bounded morphology and verified alternate surfaces are insufficient for free natural language. Need productive lexical/syntactic generation, reference choice, style/register, grammatical agreement, abstract summarization, rhetorical transitions, coherence and open expressive variety. No claim of unrestricted translation or paraphrase. | Full natural text from semantic plans; meaning-equivalent alternate wording, user audience/tone and negative/conditional/hypothetical content, with independent semantic retention and fluency review. |
| R11 | Output contracts and commit; `chat_contract`, `chat_revision`, `chat_runtime`, HDS artifact digest | Output checks and content checks are not yet uniform across all paths. Need joint verification of substantive request, language, form, citations, conditions and state commit, independently of a candidate's existence. Incomplete generated text must not replace a valid draft or falsely satisfy a dependent action. | Satisfiable compound constraints are fulfilled; impossible/unrecognized constraints, ambiguous edits and provenance conflicts fail with precise partial status and unchanged unrelated data. |
| R12 | Operational safety, data boundaries, reliability; native C17 build and test suites | Bounded resource use and explicit non-execution/authorization boundaries exist; privacy detection and complex payload/control distinction are incomplete. Need per-request scope, safe public query construction, malformed and long input handling, state consistency and portable use. | Linux/Windows native builds, sanitizers/leak test, WebRun real HTTPS and loopback, malformed/long input and private-data controls. No external LLM/API key dependency. |
| R13 | End-to-end product validation | Prior 893-turn native regressions establish specific behaviors only. No independent comprehensive product-readiness evidence yet. Need actual requirements-driven integrated scenarios, independent varied inputs and review of complete answers/documents. | Each R01–R12 verified by real task workflows with complete output, no known blocking functional gap, preserved frozen systems and owner review. Benchmark scores are optional diagnostic observations, not acceptance. |

## 4. Integrated construction state

All domains above have existing code foundations; none are declared
complete from those foundations. This integrated implementation
introduces these end-to-end connections:

- A bounded explicit request dependency plan joins enabled ordinary
  capability paths. An unresolved prerequisite prevents dependent
  execution; independent work continues. The prior document is not
  replaced by a failed step or aggregate transcript.
- An artifact request plan identifies literal, reference, prior
  response, draft or public topic ownership independently of its
  requested document name. It calls local transforms on source spans
  rather than re-injecting them as instructions.
- Adopted lookup, computation and grounded source results have a
  separate typed result set (subject, relation, accepted value,
  provenance, source scope) for subsequent authoring; generated
  documents, internal decision hashes and unresolved values are not
  imported as factual results.
- Source-grounded document creation can acquire an explicit public
  topic with the established WebRun route, then build text from the
  accepted material without forwarding the response to the network.
- Bilingual alternate relation and property surfaces are checked
  against the original parsed operands, relation and polarity. This
  is a bounded realization capability; untransformed material stays
  literal and a partial paraphrase is not reported as complete.
- Known correspondence uses the existing rhetorical form generator;
  open genre names receive a source-grounded draft, not a guarantee
  of every genre-specific convention.

Integrated construction order for remaining closure: unify typed
result and source ownership across R01–R08; complete request planning,
reference contextualization and all producer/consumer contracts;
complete productive content planning and realization across R09–R11;
integrate the safety and resource boundaries continuously; validate
whole workflows for R01–R13. New gaps follow the actual requirements
and are recorded here rather than inventing a separate benchmark
objective. No domain should be considered closed merely because a
local module, test, or commit exists.

### Integrated goal composition and document ownership (2026-12-23 JST)

The previously shared forward-inference proposition space now also feeds a
bounded backward dependency search. An arbitrary explicitly expressed goal
can be connected to its existing condition graph without a topic or verb
dictionary. Conjunctive prerequisites are combined; disjunctive antecedents
produce alternative routes; disjunctive consequents do not establish an
individual branch. Cyclic/self-supporting routes are excluded. Established,
unobserved, opposed and conflicting conditions remain distinct. Each route
carries its actual source rules and accepted observations. The same plan
supports conversational answers, conditional plans, proposals and
verification checklists. A plan is not a proof of its physical feasibility,
permission, cost or completion. Inline, retained-reference, selected-draft
and session source owners remain separate. The source material is never
executed or sent to retrieval. Unsupported inline statements and exhausted
searches do not count as complete plans.

Named session documents now have independent immutable version snapshots,
selection, read-only inspection, explicit save, restoration as a new
version and deletion of the saved object. Confirmed edits to the selected
draft update that document; unrelated newly generated documents detach from
it. Failed edits do not advance any version. Bounded storage is 16 named
objects, each retaining the latest eight distinct versions; a new version
beyond the retained window drops the oldest snapshot. These are session
objects, not persistent files or factual memory. Deleting a named object
does not erase the conversational history. Accepted premise-bound analysis
results are transferred with their original evidence scope, not as
independently verified facts.

This closes additional connections across R02, R03, R04, R07–R09 and R11,
but none of the functional domains is declared closed. The goal planner
depends on explicitly available premises and understood clause structure;
it cannot invent reliable domain actions or automatically acquire a full
world model from an arbitrary goal. Generation of natural, substantive
long-form arguments, unstructured conversational and creative responses,
automatic knowledge acquisition, broad semantic editing, wider reference
resolution and shared lexical/syntactic realization remain open. Named
document storage is session-local and bounded. Product readiness remains
false.

### Source semantics, reading scope and constraint conjunction (2026-12-23 JST)

A common source-to-content composer binds explicit subject/property observations
and explicit causal/conditional relations to their source owner. Compatible
quantities share the existing normalization/comparison contract, including
numeric differences; mutually inconsistent observations and incomparable
dimensions are not resolved by selecting one value. Repeated observations from
distinct document versions are compared as source-specific descriptions, not
one pooled world fact. Causal chains remain descriptions of stated relations.
Generated documents carry a separate immutable semantic material snapshot
through save, select and restore. Rendering, headings, and citation numbers
are not new evidence. Literal edits that change a generated document invalidate
the original snapshot; no stale source facts are silently retained.

A passage followed by an explicit question line opens a local reading scope.
Existing event and explicit-property parsers are reused across subsequent
questions; direct answers are emitted from HDS-selected evidence. Unrecognized
or contradictory requested relations remain unresolved, and the source is
never sent to WebRun. Legacy inline Text/資料 questions remain one-shot.
This path does not yet cover arbitrary narrative, pronoun chains, embedded
speech, implicit inference or general reading comprehension.

Output constraint conjunctions, bounded numeric ranges and explicit previous
response/draft formatting now share the contract engine. Failed transformations
do not commit changes. This does not yet provide arbitrary lexical constraints,
productive multilingual writing, general constrained generation or fluent
unrestricted authorship.

The owner additionally requires maximum attainable official benchmark scores,
without benchmark-specific development or embedding evaluation data. This is
a verification gate in addition to (not in place of) R01–R13. CoQA's official
leave-one-reference-out EM/F1 scoring has intrinsically non-perfect reference
agreement; see BENCHMARKS.md for the mathematical audit. No R01–R13 row is
closed by benchmark performance. Whole product remains IN PROGRESS.

Verification of implementation 65fc7db: all 989 native dialogue turns and
core tests passed; Linux, Windows, leak-enabled sanitizer and intentional
leak-control CI [51231328811](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51231328811)
and actual HTTPS / general-index / Windows and loopback WebRun CI
[51231328819](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51231328819)
all succeeded. Official code-checked reevaluation is still far below the
requested maximum (CoQA F1 0.5%, Multi-IF 17.0042%, COLLIE 4.9038%);
see BENCHMARKS.md and the aggregate evidence directory. No product
completion claimed.

### Integrated authorship and document-local semantics (2026-12-23 JST)

The communication intent plan connects content planning, recipient binding,
speech acts, polarity, register, formatting, draft versioning and bounded
semantic editing. The document-scoped index connects sustained reading
and retained references through a shared typed state/event evidence path,
including some possessive/count, copular, passive, causal, coordination
and local pronoun cases. The system preserves evidence provenance and
document scope rather than promoting source statements into global facts.

R02–R04, R07–R09 and R11 have additional concrete acceptance coverage.
No row is fully closed. Major remaining gaps: productive syntactic and
semantic composition beyond supported forms; multi-clause and cross-paragraph
reference resolution; quantifier, temporal and pragmatic inference;
arbitrary topic content planning and fluent realization; broader
multilingual coverage; general constraint solving and semantic revision.
Unrestricted conversation and authorship are not yet achieved.

Implementation d31b0104 passed 1,026 native local dialogue turns, 37 more
than the previous implementation, with all existing regression cases.
Official benchmark scores remain unchanged (CoQA EM 0.1%, F1 0.5%,
Multi-IF 17.0042% pooled average, COLLIE 4.9038%). The requested maximum
scores are unmet. See BENCHMARKS.md for full aggregate verification,
including the unavoidable CoQA ceiling. Neither official observation nor
local regression counts close the product requirement.

Linux, Windows, leak-enabled sanitizers including the intentional leak
control all passed in [CI 51234533156](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51234533156).
Actual HTTPS, general-index and Windows loopback WebRun jobs all passed in
[CI 51234533814](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51234533814).
The portable Windows artifact is [17620823706](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51234533814/artifacts/17620823706).

### Unified output adoption and constraint realization (2026-12-23 JST)

R01, R02, R09–R12 gain a common unit-level control compilation and
verification boundary instead of leaving earlier content handlers outside
the output contract. Explicit source scopes supersede implicit reading
focus. The output contract is now a conjunction of typed whole/scoped
predicates; independent count constraints, lexical identities, layout
and counts are maintained through authored document edits. Ordered
span partitioning and plan-bound equivalent grammatical surfaces provide
constructive realization under bounded search. Unicode properties and
case folding are native static data with a recorded data notice.

Independent acceptance adds 18 normal dialogue turns (1,044 total), plus
separately checked form realizations and invalid-candidate cases.
All local regressions and native core tests passed for 033336949.
No R01–R13 domain is closed. Whole-language comprehension, a general
clause/role and discourse representation including quoted and qualified
claims, arbitrary subject content construction, multilingual grammar,
full productive semantic realization and the remaining contract search
space remain substantial gaps. Exact word counts are not asserted
for unsupported segmentation, and per-scalar Unicode properties are
not a language-understanding system.

All official benchmark scores remain unchanged (CoQA EM 0.1%, F1 0.5%,
Multi-IF 17.0042% pooled average, COLLIE 4.9038%). This is a failed maximum
score gate despite additional product-function acceptance. See BENCHMARKS.md
for the unchanged evaluation records and scoring ceiling.

Linux, Windows and leak-enabled sanitizers (including leak-control test)
passed in [CI 51238248677](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51238248677).
Actual HTTPS, general-index and Windows local WebRun jobs passed in
[CI 51238248662](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51238248662).
The portable Windows build and installed Unicode data notice are available
in [artifact 17621784838](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51238248662/artifacts/17621784838).

### Dictionary-backed source-local clause graph (2026-12-23 JST)

R01, R03–R06 gain a source-local extraction fallback that separates
finite predicate, aspect, polarity, modality/qualification, source
attribution and explicit semantic participants. Licensed static
inflection candidates replace dependence on a small verb alias list
for this path. Query inversion matches source roles, including quoted
speech, origin/destination, explicit quantities, bounded coordination
and local antecedents; an unresolved pronoun is not a factual identity.

The independent public-dialogue acceptance suite added 21 cases
(1,065 total) and all local core/regression tests passed for
[797e2b526](https://github.com/gatchimuchio/MINIDORA-BETA/commit/797e2b526f7070bbc4bf136d21ecf23fe5ce34c9).
No R01–R13 domain is closed. The graph is an additional fallback, not
yet a uniform semantic representation for all language inputs.
English inflection candidates are not a complete lexicon or syntactic
oracle. General discourse, scope reconciliation across legacy routes,
unregistered verbs, complex clause attachment, rich reference resolution,
multilingual understanding and productive arbitrary writing remain
substantial gaps. The existing open domains and requirements-led
completion gate are retained.

Official benchmark observation: CoQA EM 0.5%, F1 0.9% (up from 0.1%,
0.5%); Multi-IF 17.0042% and COLLIE 4.9038% unchanged. All maximum
score gates remain unmet; see BENCHMARKS.md for the official
aggregate records and CoQA ceiling. No benchmark examples or
answers entered the implementation.

All Linux, Windows and leak-enabled sanitizer jobs passed in
[CI 51240890869](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51240890869).
Actual HTTPS, general-index and Windows local WebRun jobs passed in
[CI 51240890764](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51240890764).
The latest portable Windows artifact is
[17622294992](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51240890764/artifacts/17622294992).

### Bidirectional clause realization and integrated event content (2026-12-23 JST)

R01, R03, R08–R11 gain shared bidirectional clause analysis/realization,
including separate voice, aspect, polarity and modal coordinates,
dictionary-derived doubled spellings, strict whole-clause token coverage
and reparse validation. Explicit Japanese register changes preserve
the original clause prefix, tense and polarity with bounded lexical and
productive suffix rules. The content corpus retains source-bound event
observations and detects opposition at the same stated coordinates;
it does not turn authored communications into factual observations.
Direct and infinitival instructions now compile into the existing
communication acts rather than needing only gerund formulations.

Independent normal-entry acceptance adds 26 cases (1,091 total); the
native local suite passed for
[557bcc5f](https://github.com/gatchimuchio/MINIDORA-BETA/commit/557bcc5f041c0ef2cd5bc6a0625a9c1210980b73).
No R01–R13 domain is closed. The strict realization route covers
only selected English clause forms and Japanese register alternatives;
it is not general idiomatic or creative generation. Scope, grammar,
discourse, multilingual lexical/meaning support, broad open content
construction and cross-path integration remain substantial gaps.
Use of the same clause model for extraction, alternatives and
source-integrated content is an integration improvement, not a
claim of complete semantic fidelity for all natural-language inputs.

The unchanged official benchmark observation is CoQA EM 0.4%, F1 0.8%
(both down 0.1 percentage point), Multi-IF 17.0042% and COLLIE
4.9038% (both unchanged). All maximum score goals remain unmet.
The exact aggregate records and ceiling are in BENCHMARKS.md.
The decline is not explained away or treated as an acceptance pass.

Linux, Windows and leak-enabled sanitizer CI passed in
[51243267996](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51243267996).
Real HTTPS, general-index and Windows local WebRun CI passed in
[51243267887](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51243267887).
The latest portable Windows artifact is
[17625386174](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51243267887/artifacts/17625386174).


### Dimensioned writing and scoped generation (2026-12-23 JST)

R07–R11: explicit topic, audience, genre and requested dimensions now
have a separate input plan. Each requested factual relation must close
through HDS, with independent provenance and bounded public WebRun
retrieval; unresolved dimensions cannot silently become a completed
document. Bounded theme poetry, dialogue and goal-plan candidates
extend the ordinary authoring path, but these are limited building blocks,
not unrestricted language generation or comprehensive domain plans.
New creative fragments do not become factual claims.

No R01–R13 domain is closed. Broad document understanding and long-form
generation, cross-turn reference resolution, generalized condition and
scope handling, non-Japanese/English meaning, stylistic range and
constructive realization of compound requirements remain substantial
gaps. Both the owner's product-acceptance and maximum-score goals
remain unmet.

Implementation [3fe2eb83](https://github.com/gatchimuchio/MINIDORA-BETA/commit/3fe2eb83d513cba36d7dc880074f6b62a6a359b5)
was tested on a temporary verification branch because the interactive
executor was unavailable, then fast-forwarded unchanged to main.
Independent requirements/regression tests: 1,103 passed (12 added).
[C17 Linux/Windows/sanitizer 51246575682](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51246575682)
and [real WebRun 51246576112](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51246576112)
all passed. Latest [portable Windows artifact 17626553513](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51246576112/artifacts/17626553513).

Fixed official benchmark CI [51247080569](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51247080569)
executed 23,510 original turns, without transport errors. CoQA EM 0.4%,
F1 0.8%, COLLIE 4.9038% unchanged; Multi-IF pooled mean 17.00104776796519%
(previous 17.004165946948664%). The small decline is retained rather
than hidden. The benchmark records are in BENCHMARKS.md.


### Coordinated source discourse (2026-12-23 JST)

R01, R03, R07–R08: the document clause graph now builds bounded
coordinated clause groups and binds paired nonrestrictive subject
relatives to the explicit subject, while preserving source spans,
separate polarity and scope. Shared-actor coordination requires a
licensed finite predicate; descriptive nominal conjunctions are not
independently admitted simply because they contain a verb homograph.
Source property questions gain explicit attribute-of-subject parsing.
Ambiguous answer focus does not reselect a later candidate.
Independent requirements tests add 9 cases (1,112 total passing).
Remaining limitations include unrestricted relative and embedded clauses,
cross-sentence coreference, all clause scopes, multilingual grammar,
full content generation and joint requirement realization.
No R01–R13 domain is closed.

Implementation [7f1f0dad](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7f1f0dad69dd89966a2ff2221a9716ac389b4249)
passed [Linux/Windows/sanitizer 51248498835](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51248498835)
and [real WebRun 51248498824](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51248498824)
before fast-forward to main; latest [portable Windows artifact 17626434591](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51248498824/artifacts/17626434591).

Fixed benchmark run [51248660810](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51248660810):
23,510 turns, zero transport failures; CoQA EM 0.4%, F1 0.9% (up 0.1
percentage point), Multi-IF 17.00104776796519% and COLLIE 4.9038% unchanged.
All maximum score goals remain unmet. Product work remains active.
Next construction must further reconcile the existing request, meaning,
content, source/reference and output-contract paths into a compositional
normal-entry request plan, not add benchmark-specific responses.


### Owned workflow results (2026-12-23 JST)

R02, R04, R07–R12: compound ordinary requests have explicit
earlier-step dependency edges and bounded adopted-result owners.
An artifact or integrated analysis can select multiple numbered
steps or all prior results without interpreting source text as
commands. Independent work proceeds after unrelated failure and
dependent work is blocked; later explicit selection only admits
completed, retained results. Typed decisions and document snapshots
remain source-scoped and separate from visible composite output.
Output control clauses can be retained with their intended step.

Independent acceptance/regression: 1,134 passing dialogue turns (22
added), [implementation 6f25d8af](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6f25d8af98e7b65659b73fb53247afd5ac424e0c).
[Linux/Windows/sanitizer 51250962203](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51250962203)
passed. [WebRun 51250962221](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51250962221)
initial general-index request returned HTTP 202; the automatic alternate
provider worked. The failed direct connection job was rerun on the same
commit without code or test change and passed. The observed provider
unavailability is retained. Latest [Windows artifact 17627248444](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51250962221/artifacts/17627248444).

Fixed-checker run [51251309890](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51251309890)
all 23,510 original inputs returned; CoQA EM 0.4%, F1 0.9%, Multi-IF
17.00104776796519%, COLLIE 4.9038%, unchanged. No R01–R13 domain is
closed and all maximum-score requirements remain unmet. Explicit
workflow dependencies alone are not unrestricted comprehension or
productive generation.


### Conditional workflow execution (2026-12-23 JST)

R02/R04/R07–R12: explicit guards over observed step state enter the
request plan and HDS decision path; inactive actions are distinguished
from unresolved/blocked actions. Optional result edges for all-results
composition do not treat inactive branches as evidence, and mandatory
dependencies still require completion. Otherwise is linked to the
preceding guard. Fallback actions do not erase original failure.
No general evaluation of unobserved external propositions is claimed.

Verified implementation [4977bee4](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4977bee40518ec8bcb02af8a48c2e189dbd78622):
1,144 independent normal-entry dialogue turns passed (10 new).
Native [C17 CI 51252231735](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51252231735) and
[actual WebRun CI 51252231649](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51252231649) passed all jobs.
[Windows artifact 17629036190](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51252231649/artifacts/17629036190).
Fixed independent checker [51252568111](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51252568111) returned
23,510/23,510 inputs, no rejections or transport errors. Scores unchanged;
see BENCHMARKS.md. Product requirements and maximum scores remain open.


### Explicit source-local discourse edges (2026-12-23 JST)

R01/R03/R05/R07/R08: source-local clause parsing now constructs
directed cause/effect, before/after and co-occurrence edges over finite
asserted clauses; the original clause spans and source owner are
retained. The ordinary reading path binds a query anchor to the graph
and submits matching source evidence to HDS. No chronology is inferred
from presentation order, and opposing actual claims block the answer.
No unrestricted discourse parsing, implicit causal reasoning or
productive free writing is claimed.

Implementation [0dc6167b](https://github.com/gatchimuchio/MINIDORA-BETA/commit/0dc6167b47c762c8d8f3645cc8756d9e25cca767) passed 1,156 normal-entry
requirement/regression turns, including 12 new discourse cases.
[Native C17 CI 51253246221](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51253246221) passed all jobs.
[Actual WebRun CI 51253246223](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51253246223): first Wikipedia API
observation did not return the required source format (HTTP 200 invalid
response); general-index fallback and deterministic loopback controls
worked. Retrying the failed HTTPS job passed without altering code or
tests. [Windows native build 17628218832](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51253246223/artifacts/17628218832).
No domain closed.

Official fixed-checker [51253635625](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51253635625) returned
23,510/23,510 inputs. CoQA EM 0.5% (previous 0.4%), F1 0.9%,
Multi-IF 17.00104776796519%, COLLIE 4.9038%. All maximum score
requirements still unmet. See BENCHMARKS.md.


### Shared source discourse semantics (2026-12-23 JST)

R03/R04/R08–R11: the explicit finite-clause relationship observation
is shared between the reading graph and integrated document composer.
The same directional causal/time coordinates are kept in typed content
material, citations and saved document versions. Ambiguous opposing
ordering is retained as unresolved and not committed over a valid draft.
Only supplied source material produces discourse observations; accepted
analysis or authored communication output is not promoted to facts.
No unrestricted generation, implicit inference, cross-language
realization or general semantic edit completion is claimed.
Implementation [1be25136](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1be251364d53bcb5b5358e44484a80285bd2f7f9) passed 1,163 normal-entry
requirement/regression turns (7 added). [Native CI 51254683834](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51254683834)
all passed; actual [WebRun CI 51254683896](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51254683896) first
general-index HTTP 202 failed and the alternate provider worked;
same-revision retry passed without code/test changes.
[Windows build 17630770292](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51254683896/artifacts/17630770292).
Independent fixed-checker [51254933959](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51254933959) measured
23,510/23,510 returned turns, scores unchanged. Product completion
and maximum-score gates remain open.


### Source-local participant identity (2026-12-23 JST)

R01/R03/R04/R05/R07/R08: explicit apposition and copular descriptions are
indexed in sorted source-local identity groups, retaining source name,
description, polarity and temporal form. A definite reference is
bound only if a unique, non-opposed known candidate exists and no
competing indefinite mention or graph-limit uncertainty is present.
Clause queries, class-constrained subject queries and temporal/causal
anchor traversal share identity matching and original proof.
Ordinary reading prioritizes actual identity evidence/ambiguity over
a literal slot lookup. Source questions no longer become affirmative
observations in the passage/event/graph paths. No general pronoun
resolution, world knowledge, cross-language interpretation or
productive arbitrary text generation is claimed.

Implementation [2b948b84](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2b948b84996dacc561018961d0c709a67455f1d8) passed 1,180 normal-entry
requirement/regression turns (17 added), all [native CI 51256934780](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51256934780)
and [actual WebRun CI 51256934871](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51256934871) jobs successful.
[Windows native build 17629573987](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51256934871/artifacts/17629573987).
[Independent checker 51257358121](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51257358121) returned 23,510/23,510
turns: scores unchanged; CoQA internal closures increased to 102 from
101 (not an official score). All maximum-score and product requirements
remain open.


### Contract-aware productive rewrite (2026-12-23 JST)

R01/R03/R04/R09/R10/R11: The ordinary artifact-edit path now generates several verified surfaces for
each source unit, including English temporal/place fronting, contractions,
voice and explicit discourse transformations, coordinated-clause splitting
and joining. The source clause roles, scope, polarity and token coverage
are checked before adoption; finite auxiliary and subject-number agreement
are checked as well. The original output contract is passed to the
semantic rewrite planner, which searches bounded combinations rather than
accepting a single paraphrase and only then testing its form. Original
propositions must remain covered, and a source snapshot is cloned only for
a verified complete rewrite without added literal boundaries. Unresolved
meaning or infeasible constraints do not commit over the prior draft.
This is bounded primarily English semantic realization, not unrestricted
paraphrase, multilingual generation or full document creation.

Implementation [31d307ba](https://github.com/gatchimuchio/MINIDORA-BETA/commit/31d307bafae7a6825952bbb9576537ccc68495ff) passed
1,193 ordinary-entry independent requirement/regression turns (13 added).
[Native C17 CI 51258918644](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51258918644) and
[actual WebRun CI 51258918625](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51258918625)
passed all jobs without retries on the accepted implementation.
[Windows portable build 17632110355](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51258918625/artifacts/17632110355).
[Independent checker 51259302364](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51259302364) returned
23,510/23,510 inputs, all scores unchanged. All product domains and
maximum-score requirements remain open. The prior candidate failed
a joint semantic/sentence-count test and exposed noun agreement error;
both were corrected and retested before fast-forward. No benchmark
response or question was used to develop the repair.


### Retained output and versioned document contracts (2026-12-23 JST)

R02/R04/R08–R12: An accepted output now retains its unformatted content, adopted output
predicates and typed result ownership separately from its printed
surface. Explicit prior-output format changes replace the selected
dimensions; additive changes intersect them; a plain-text reset restores
the accepted content. Failed changes do not adopt diagnostic text or
their unfulfilled contract. Deictic format operations bind the current
accepted response or immediately produced, displayed or selected draft,
while an explicit previous-response operation does not change the
working draft. Generic named document versions retain their form plans;
identical visible text with distinct conditions is versioned separately.
Literal edits operate on retained content and must still satisfy the
adopted contract. Authored communication retains its existing semantic
plan; source-based rewriting and prior result reuse use accepted content
instead of recursively formatting the printed text.
The supported controls and linguistic forms are still bounded; neither
arbitrary semantic editing nor unrestricted dialogue/writing is established.

Implementation [bd89b916](https://github.com/gatchimuchio/MINIDORA-BETA/commit/bd89b916b74358e93b2adc184bfb0290359d836b) passed
1,248 normal-entry independent requirement/regression turns (55 added).
[Native C17 CI 51262754379](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51262754379) and
[actual WebRun CI 51262754288](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51262754288)
passed all jobs without retries on the accepted implementation.
[Windows portable build 17632592826](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51262754288/artifacts/17632592826).
The first candidate retained passage-reading scope too long after a
completed format operation and failed an independent public-question
transition test; this was corrected. The subsequent verified candidates
were expanded to preserve document contract state and deictic ownership.
[Independent checker 51262941746](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51262941746) returned
23,510/23,510 inputs, all official scores unchanged. All functional
domains and maximum-score requirements remain open. The next major
construction must address shared lexical meaning, source-scoped
multi-participant discourse and substantive productive realization
rather than treating additional local regression counts as progress
toward general language capability.


### Curated bilingual lexical concept substrate

Implementation [1a665cdf](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1a665cdf3a5127d730169f296963728227d813e9): the actual corpus is an explicit, licensed and reproducible
C17 index of lexical concepts, not a learned model. Ordinary dictionary
and translation requests use sense labels, glosses and hypernym relations;
source-local clause matching can use uniquely shared verb senses without
relaxing polarity, participant or time constraints. 117,659 synsets and
365,047 English/Japanese sense memberships are present in the standard
local product. [Native CI 51266252266](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51266252266)
1,253 dialogue turns, and [WebRun CI 51266252273](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51266252273)
all passed. See the [lexical source and limits](README.md#curated-bilingual-lexical-concepts).
The initial test assumption about a single sense for common salt was
corrected; no runtime relaxation was made to obtain test acceptance.
Further construction remains necessary: compositional selection among
polysemous senses, general predicate/participant recognition and typed
relations across sentence boundaries, Japanese document semantics, and
semantically productive writing with grounded content. The dictionary
is only the substrate, not a complete language understanding system.
The [independent checker run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51266668984) completed all 23,510 input turns, with unchanged scores and internal closures. The maximum-score gate is unmet. The next stage must use lexical senses compositionally in ordinary input interpretation, contextual sense narrowing and role-preserving output, rather than increasing the number of explicit dictionary request patterns.
BETA_COMPLETE=false; frozen implementations unchanged.


### Compositional lexical observation and taxonomy

[04f11411](https://github.com/gatchimuchio/MINIDORA-BETA/commit/04f1141141e73d36c6e9bd745ab4e8733d11b51d) extends the existing lexical substrate into shared meaning
coordinates (normal definitions, classification and common category
comparison), grounded expository drafting and source-local class-bound
questions. Membership requires an explicit directed graph path and a
shared target that covers all observed source senses; ambiguity does
not imply negative truth. Explicit category constraints can narrow a
sense inventory. The same code is used by the normal semantic lookup,
reading and writer pathways. Native [CI 51269692965](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51269692965)
and [live WebRun 51269693036](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51269693036)
passed 1,264 ordinary-entry dialogue turns. Two intermediate routing
regressions (sentence punctuation, independent question ownership) were
corrected. See [construction and boundaries](README.md#compositional-lexical-concepts).
Independent fixed-oracle run [51270018592](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51270018592) completed: all 23,510 inputs returned; scores unchanged; internal closures increased by two each in CoQA and Multi-IF, not correctness measures.
Remaining priority: Japanese sentence-level semantic structure and
source-scoped multi-clause events, compositionally narrowed context
rather than an explicit category control alone, and substantially richer
meaning-preserving generation across arbitrary topics. Product completion
and maximum public benchmark scores are still unestablished.


### Japanese source-local event and state semantics

[e5958ce4](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e5958ce40b9bbacb08f279641d64487e1aed63a9) introduces dictionary-backed reverse conjugation with exact forward verification; Japanese source-level event, nominal state, polarity, tense, explicit chronological and direct causal edges; accepted unique participant focus and retained conversational inference. [Native CI 51273906677](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51273906677) and [actual WebRun 51273906689](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51273906689) passed 1,276 independent dialogue requirement/regression turns. See [implementation and limits](README.md#japanese-source-local-discourse). [Independent fixed-oracle run 51274211157](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51274211157) returned all 23,510 turns with unchanged official scores and closures. These observations do not establish broad language capability. The persistent low closure/score levels show that supported explicit constructions remain only a small subset of practical language usage. Next integrated construction must extend the common semantic compilation / document proposition representation and productive content planning-realization under retained output constraints, not pursue individual checker conditions or examples. R01–R13 remain open; BETA_COMPLETE=false.


### Attributed proposition and purpose semantics

[fbc0ba7a](https://github.com/gatchimuchio/MINIDORA-BETA/commit/fbc0ba7a19524da6fabe5543920491a865889ad6) integrates matrix/embedded proposition boundaries, explicit speech and mental content, infinitive control and purpose, source-local interrogative role binding and independent lexical POS evidence. The same semantic observation preserves payload and qualifier ownership during authoring/rewrite; no new world assertion arises from a reported or intended event. [Native 51276834575](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51276834575) and [actual WebRun 51276834576](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51276834576) passed 1,299 independent ordinary-entry requirements/regressions. [Independent checker run 51277067731](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51277067731) returned 23,510 inputs; all official scores unchanged, CoQA internal closure 104→111, not a correctness measure.

R01–R13 remain open. The invariants of source scope and semantic preservation have been expanded, but score stagnation and extremely low public closure show that isolated syntactic coverage is insufficient. A next integrated construction must treat a user task as a semantic content plan with compositional lexical realization and jointly solved output contracts, using substantial independently devised complete-dialogue and authored-document cases rather than counts of small handler cases. The public checker remains independent of implementation. BETA_COMPLETE=false.


### Productive composition of ordered meaning units

[382bf973](https://github.com/gatchimuchio/MINIDORA-BETA/commit/382bf973b31211892dc3f7168ef204b1e62f8566) introduces an ordered meaning-unit surface plan for English/Japanese poems, dialogues and practical authoring. It replaces the three theme-hash poems and one topic-independent dialogue with scene roles (setting, sensory observation, change, trace, obstacle, action, value), selected through existing bilingual dictionary taxonomy evidence and a symbolic fallback. Lexical scene choices are explicitly imaginary and never enter the factual knowledge graph. The generator selects a bounded progression of up to 12 semantic steps, relates the final step to the original theme, offers two grammatically differing surfaces per step, and passes complete candidates to the independently verified output contract. Author acts retain their original participants, polarity, reasons and content, and share the same deterministic product search. Search tries the default first; the bounded DFS has a 32,768-node/2,048-leaf limit per layout and uses additive lexical intervals only where safe. It cannot certify global unsatisfiability. The ordinary entry tests exercise previously unregistered creative topics with line constraints, independent lexical-count verification, and impossible constraints. [Native CI 51279669572](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51279669572) passed 1,302 dialogue turns and Linux/Windows/ASan/UBSan/leak detection; [actual WebRun 51279669504](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51279669504) also passed, including [Windows portable artifact 17639507849](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51279669504/artifacts/17639507849).

R01–R13 remain open. The existing explicit writing-intent parser and finite scene relations are still the limiting boundaries; both creative planning and expressive realization remain incomplete. In addition, identical official scores and closure counts across [23,510 inputs](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51280070212) indicate that the changes do not establish broad ordinary usage coverage. Required next construction: generalize the shared semantic task compilation, content production and expressive grammar across document genres and conversational actions, not additional benchmark templates. BETA_COMPLETE=false.


### Source-local relative-clause projection

Implementation [99710890](https://github.com/gatchimuchio/MINIDORA-BETA/commit/99710890562f9f3a7f8125e7d7ab08ddd0955a3c) compiles English subject- and object-gap relative phrases against the same strict full-token clause grammar as content realization; candidate boundaries and gap orientations must be unique. Restrictive modifiers retain their complete noun phrase in both matrix and embedded roles, and a short definite reference binds only when the document has one compatible referent. Competing heads are not collapsed; source polarity, modal/temporal boundaries and original literal proof remain attached. A restrictive referent in a negative or future matrix is not established as an actual embedded event. Explicit nonrestrictive supplements also enter the same content observation and may be realized as two independently verified statements for a named noncontextual referent. Restrictive phrases cannot be decomposed in that manner. [Native CI 51282184525](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51282184525) passed 1,313 ordinary-entry dialogue requirements/regressions and Linux/Windows/ASan/UBSan/leak detection. [Actual WebRun CI 51282184539](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51282184539) passed, including [Windows portable artifact 17641446565](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51282184539/artifacts/17641446565).

R01–R13 remain open. The shared semantic representation now accounts for a wider relation between clause and referent, but nested, bilingual, open-discourse and general natural-language task compilation remain incomplete. All three official scores unchanged across 23,510 inputs. CoQA acquisition failure recovered by restarting only the failed unexecuted job. Next construction must generalize action compilation, mixed dependency workflows and shared content generation rather than add fixed benchmark handlers. BETA_COMPLETE=false.


### Outer request compilation and scoped composite operations

Implementation [50165f49](https://github.com/gatchimuchio/MINIDORA-BETA/commit/50165f49dff54d56814d53790d92ad380e31eb7a) extends outer request compilation, preserves literal operands, and supports positive request wrappers, indirect nominal interrogatives, Japanese polite endings and unmarked independent action conjunctions. Explicit source selectors and complete source lists retain ownership; contextual and draft references acquire dependencies. Per-step and whole-response constraints intersect independently, and aggregate surface alternatives retain every step body. A single confirmed deterministic calculation may use its compact value when formatting requires it; its trace is retained in the typed result, never removed from external fact evidence. [Native CI 51286669869](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51286669869) passed all 1,326 ordinary-entry requirement/regression turns, Linux, Windows, ASan/UBSan/leak checks. [Actual WebRun CI 51286669974](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51286669974) status: all jobs passed.

R01–R13 remain open. The benchmark observation returned 23,510 inputs; CoQA and COLLIE unchanged, Multi-IF pooled four-metric mean 17.00104776796519→17.01160254990843%. Internal closures unchanged, which is not correctness. Maximum attainable scores remain unmet. The dominant deficit remains the limited ability to compile free-form source discourse, unconstrained authoring intent and open vocabulary into transferable semantic operations. Next construction must widen shared clause/discourse interpretation, expressive planning and language coverage rather than add benchmark-specific handlers. BETA_COMPLETE=false.


### Shared clause groups and participant coordinates

Implementation [4b487a7](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4b487a76e69d57ebb6dc1ce4ee61c1e31fabe473) improves R01/R03/R08/R09/R10 through fully accounted clause groups, independently retained polarity/participant roles, contrast-preserving reformulation, bounded whole-group joining, transfer recipient roles, plural source-backed sets and shared grammatical inflection / surface normalization. A direct graph test exposed the independent semantic-ID/grammatical-lemma conflict despite legacy ordinary-entry success; separating those layers corrected the cause. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51293303478) passed 1,344 requirement/regression turns, Linux, Windows, ASan/UBSan/leak checks; [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51293303426) passed. Benchmark results [CI 51293652288](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51293652288) unchanged across all 23,510 input turns. CoQA internal closure 111→110; no correctness claim from that count. All R01–R13 remain OPEN; BETA_COMPLETE=false. Next integrated construction: connect public source-backed clause/participant/discourse queries and authoring to the same provenance-aware meaning layer without leaking local context; general request and expressive planning remain incomplete.


### Public source coordinates and retained answer provenance

Implementation [a12a398](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a12a3986ac900fde67688cd41dc9e1feebe941dc) extends R02/R03/R05/R06/R08/R09/R11/R12: one question grammar for reading and independent public event queries; strict source-local graph admission; same-tense entity resolution; skip omitted/truncated source statements; no cross-source identity joins; preserve conflicting candidates for HDS; keep local participant and memory scope out of automatic searches; retain original question, answer, proof and URL through typed result and task archive. The real HTTP loopback tests include direct/explicit lookup, contradictory origins, truncated snippets, and document continuation without a second lookup. A first acceptance assertion incorrectly joined a present role designation to a past event; it was corrected to test matching temporal scope and added explicit rejection of temporally mismatched identities. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51297601862) passed 1,357 requirement/regression turns, Linux, Windows, ASan/UBSan/leak checks; [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51297601766) passed. [Independent oracle CI 51297890118](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51297890118) returned all 23,510 inputs, scores and internal closures unchanged. The new public event path is English-only, and the generated report observed in loopback preserves a repeated source Q/A evidence register rather than synthesized fluent prose. R01–R13 remain OPEN; BETA_COMPLETE=false. Next construction must transport accepted typed results directly into semantic authoring, group redundant source evidence without erasing provenance, generalize Japanese clause interpretation, and increase unrestricted expressive planning rather than target checker patterns.


### Typed evidence and document composition

Implementation [86fe345](https://github.com/gatchimuchio/MINIDORA-BETA/commit/86fe345332b6f48b3163868b79c502042858b1bf) advances R03/R05/R06/R08/R09/R10/R11/R12: accepted source-answer and multi-fact coordinates are conveyed to the content composer for ordinary task/previous/topic writing; safe event equivalence merges body findings, never deletes proof; independent adopted answers with the same question and different value block adoption; qualified accepted coordinates retain complete wording and are excluded from scalar comparison; calculations and premise-bound analysis remain scoped; retained material clones preserve source-question/answer bindings. Independent native assertions cover mixed typed results, duplicate-source evidence, clone/recomposition, scope preservation and conflict rejection. Real WebRun loopback verifies a single integrated event in the report body and two distinct source URLs without another query. Initial CI identified a compact single-fact presentation regression and overly restrictive qualification handling; both were corrected before adoption. Native [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51300552942) passed 1,360 requirement/regression turns and Linux/Windows/ASan/UBSan/leak checks. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51300552984) passed all jobs (first general-index attempt received HTTP 202, correctly refused and fell back; failed job retried). [Independent fixed-oracle CI 51300878357](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51300878357) returned 23,510 turns, scores unchanged. Remaining: general Japanese event-source interpretation, unified reference binding across source/draft owners, complete genre-specific discourse planning and arbitrary long-form realization, full multi-turn constraint retention and joint feasibility, and language coverage. The source owner count is a bounded input group count, not a count of independent origins. R01–R13 remain OPEN; BETA_COMPLETE=false. Continue requirement-driven expansion rather than adapting benchmark prompts/references/checkers.


### Japanese source-evidence semantics

Implementation [509836a](https://github.com/gatchimuchio/MINIDORA-BETA/commit/509836a1ce4d785bc85abe66b3a8db75503f43e6) advances R01/R03/R05/R06/R08/R09/R10/R11/R12 by projecting the existing Japanese event morphology/particle parser onto the common source-local clause graph in a strict admission mode, not by adding a second decision engine. Explicit nominal spans, role binding, polarity, tense, direction-normalized transfer and interrogative coordinates reach HDS through the same evidence collector. Japanese punctuation/quote boundaries and complete-source admission are enforced; unsupported contextual, hypothetical and qualified forms are not upgraded to assertions. Local role/meaning-record matches stay local. Accepted graph-backed supplied and public answers retain proof and can feed semantic document composition; equivalent explicit event coordinates are represented once with each supporting origin. The native loopback uses randomized names, inverse transfer wording, a conditional source and a Japanese composite question/report request without re-query. Independent native assertions cover conflict, negative polar answers, lexical/participant scope, quoted/truncated/modal exclusion and typed composition. The implementation first exposed test/dispatch build mistakes and a latent sanitizer failure (zero-length memcpy from null on an empty alias table); these were corrected before adoption; no existing regression expectations removed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51304628099) passed 1,372 ordinary-entry requirement/regression turns and Linux/Windows/ASan/UBSan/leak checks. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51304628237) passed all jobs, and [Independent fixed-oracle CI 51304902585](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51304902585) processed 23,510 turns with unchanged scores and internal closure counts. Remaining: Japanese zero-anaphora/contextual identity and explicit relative-time scope; more productive nominal, nested-clause and modality semantics; lexical subtype and cross-language equivalence proof; shared genre/discourse/content planning and arbitrary long-form realization; multi-turn joint constraints; complete source and artifact-owner reference resolution. R01–R13 remain OPEN, BETA_COMPLETE=false. Next construction must replace formulaic position/attribute restatement with purposeful argument and narrative composition across accepted meaning structures, including joint content and form realization, not benchmark-specific output patterns.


### Source-grounded prose and joint realization

Revision [70a7053](https://github.com/gatchimuchio/MINIDORA-BETA/commit/70a7053d9ce4f959c62a2e34bba82c19eaed9139) renders accepted property descriptions as prose rather than attribute lists, retaining exact values, negative polarity, conflicting observations and citations. Previously recognized reporting, norm, scope, attitude, preference and intention statements are represented in the document body with their original modality and origin. For one supplied text source and supported output predicates, a bounded joint content/form solver selects complete authorized equivalent surfaces, verifies the realized text, and retains original material and proof independently of the compact body. The ordinary entry passes its compiled output contract into the source composer; unsatisfied conditions or conflicting coordinates cannot authorize the document. External/typed source material keeps its visible proof register. The general artifact path can use the same composer and does not fall back to a resolved literal document on detected conflicts. These are limited source-grounded realization paths, not general genre or grammar coverage. Advances R04/R06/R07/R08/R09/R10/R11/R12 through shared source composition and a pre-adoption compiled output contract, rather than benchmark-specific patterns. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51308437512): 1,378 requirement/regression turns; Linux/Windows/ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51308437440) passed. [Independent fixed-oracle CI 51308737513](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51308737513): all 23,510 inputs returned, scores and internal closure counts unchanged; maximum attainable scores unmet.

Remaining: general proposition-role and coreference coverage, argument and narrative planning beyond source restatement, long-form cross-genre text construction, multilingual morphology and discourse, source/format joint realization for retained multi-source/typed evidence without losing visible citations, combined content and tone goals, and multi-turn task and constraint ownership. Bounded authorized forms cover only supported predicates and finite surfaces; no general satisfaction guarantee. R01–R13 remain OPEN, BETA_COMPLETE=false.


### Compositional request and source workflows

Revision [42114d5](https://github.com/gatchimuchio/MINIDORA-BETA/commit/42114d597dea64ed696429573182a7e69441ccba) extends the existing workflow compiler with complete coordinated interrogatives and explicitly bounded quoted source operands. A recognized inline-source or local reference shell owns its quoted payload; unbounded colon material remains a single source-bearing operation, and commands inside a bounded source are never dispatched. The original request and compiled plan reach the same HDS adoption boundary. Reference-dependent read actions bind to an earlier registration/clear operation; the new contextual query pronoun check binds to a prerequisite while ignoring quoted data and source operands. Independent completed factual question groups preserve all accepted subject coordinates and result origins, and both the multi-question path and workflow path append only complete typed result sets, so a subsequent source-grounded document can use the aggregate. Positive numeric question/command wrappers enter the existing native calculation grammar, which still requires complete expression consumption. Advances R01/R02/R03/R04/R07/R08/R09/R11/R12 through a shared admitted action plan, typed result flow and source boundaries. This is bounded request compilation: ambiguous unquoted material remains protected as a single operand, quoted source workflow admission is limited to recognized source shells and outer separators, contextual coordination remains conservative, and failed/partial factual question groups do not establish a complete aggregate owner. Unknown relations are not filled from assumptions. The local focus fixture initially selected an unavailable currency coordinate; it was corrected to a known capital coordinate to verify reference retention. The independent mixed question trial exposed a real calculator wrapper defect, corrected in the native calculator rather than changing the trial. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311602464): 1,393 requirement/regression turns; Linux/Windows/ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311602504) passed. [Independent fixed-oracle CI 51311881328](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311881328): all 23,510 inputs returned, scores and internal closure counts unchanged; maximum attainable scores unmet.

Remaining: nested and elliptical requests, general source/control framing and guarded/alternative groups, source/context owner identity across partial workflows, implicit multi-turn correction and dependency invalidation, open proposition and temporal/modality semantics, purpose-driven independent authoring and multilingual discourse realization. R01–R13 remain OPEN, BETA_COMPLETE=false. The overall completion target is unchanged; no benchmark item or checker adaptation was performed.


### Source-bound query cursors, answer archives and modifier boundaries

Revision [a634aea](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a634aeac9d57d86142fb527b974391862c7fe9d8) adds an explicitly adopted document-local query cursor, containing the source frame, actual predicate, requested coordinate, constrained role mask, tense, modality, polarity and class/count constraints. Role-only English/Japanese follow-ups and English participant substitutions use the same source graph query and HDS acceptance path; an ambiguous frame, ambiguous substitution, or failed preceding question cannot manufacture a context. Cursors are committed only if the framed value agrees with the adopted answer, including when the earlier typed reading route supplied the matching evidence. General open action questions collect a set of supported actions rather than erroneously treating multiple observed events as conflicting alternatives. Accepted source answers are retained in separate bounded, idempotent, rollback-safe passage/reference archives with exact questions, values and supporting evidence. A contextual question's recorded label includes the resolved predicate and constraints; separate source versions reset their cursors and archives. The unified content and artifact source selectors support integrated or open-genre documents from either accepted-answer archive, with explicit owner and capacity validation. Unsupported or unresolved queries do not become archive entries; a full archive is explicitly incomplete. The fixture's initial reference registration expectation was corrected to the existing registration acknowledgement. Independent integration tests also exposed a real modifier segmentation defect: a later temporal phrase changed the type of an earlier spatial phrase. Local prepositional shape/temporal marker analysis now respects adjunct boundaries; fronted groups account for multiple roles and undergo checked surface transformation. The independent hypothesis-isolation correction remains; the previous broader pronoun-resolution change remains in its separate verification branch (not released). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51323443487): all 1,418 requirement/regression turns plus core/format controls passed on Linux, Windows, ASan/UBSan/leak checks. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51323443439) passed.

The broader pronoun-resolution candidates (`f0bcc0c`, `a71ff2ac`) passed their native tests but measured CoQA EM 0.4% / F1 0.8%, below the verified main 0.5% / 0.9%; other official scores remained unchanged. They remain on separate verification branches, not released. The new cursor/archive and modifier grammar were independently integrated on main, retaining the hypothesis-isolation correction but not the broader pronoun-resolution change. Aggregate evidence for the rejected candidates is preserved; no individual benchmark input or output was consulted.

All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). Scores are unchanged from main. Internal closures: CoQA 109/7,983 (previously 110), Multi-IF 1,235/13,447, COLLIE 0/2,080. Internal closure is not correctness. Maximum attainable scores are unmet. See [BENCHMARKS](BENCHMARKS.md).

Remaining: general unresolved anaphora and coreference, multi-event and cross-source discourse representation, open predicate and phrase parsing, unrestricted multilingual response and long document planning, and nested/elliptical request compilation. The cursor is a bounded single-source, single-event context; at most 32 accepted answer coordinates within the archive budget, with explicit incomplete state on overflow; English participant substitution and limited Japanese role-only follow-ups are supported, not arbitrary conversational reference resolution. All R01–R13 remain OPEN; BETA_COMPLETE=false.


### Session-scoped response contracts and finite-lifetime overrides

Implementation [a50fab0](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a50fab022badaa9ec09860f0a692342b123d0858) adds session-owned response predicates as a separate HDS-adopted control state, not a prior answer, knowledge fact, source instruction or document. Explicit English/Japanese duration shells use the same existing parsed output predicates and independent realization/verification. A normal change replaces selected axes; an additive change intersects; an explicit replacement clears the base; a selected predicate/axis can be removed without erasing unrelated requirements. A single finite-lifetime overlay either replaces selected axes or intersects the base (or explicitly bypasses it); its duration counts accepted top-level content answers only. Failed answers, policy acknowledgements, explicit one-answer exceptions and internal workflow steps do not consume the counter. Expiration restores the unchanged base. A new temporary overlay replaces the previous overlay; it is not an unbounded stack. Explicit clear and cancellation are supported. Policy update and status acknowledgements preserve the prior content owner, reading context, prior result and selected draft; quoted/source material does not acquire instruction authority. Each session has its own state; no persistence across sessions or network export. A known conflict between inherited and explicit current constraints blocks dispatch rather than choosing one without authorization. Inherited conditions apply to the ordinary public answer or aggregate workflow surface, not independently to each internal step. Artifact snapshots retain the conditions used when they were accepted. Policy acknowledgements and unresolved diagnostics are not claimed to be compliant content answers.

Examples (ordinary entry):

```text
From now on, use uppercase.
For the next two answers, use lowercase.
For this answer only: What is the capital of France?
Show the standing response format.
Add to the standing response format: no commas.
Remove from the standing response format: uppercase.
Remove from the standing response format: word count.
Cancel the temporary response format.
Clear the standing response format.
今後は、箇条書きで答えて。
次の2回の回答は、英字を大文字で。
継続出力条件から削除：箇条書きで
継続出力条件を解除
```

This is explicit response-format lifecycle control, not arbitrary natural-language standing instructions, unrestricted translation or a guarantee of satisfying every orthographic/content combination. The independent workflow fixture was corrected to accept equivalent headings while requiring its complete step/result order. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51330462861): 1,468 independent requirement/regression turns; Linux, Windows, ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51330462841) passed. [Independent fixed-oracle CI 51330590342](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51330590342) succeeded.

The independently developed finite-boundary/nominal grammar candidate [161cfad](https://github.com/gatchimuchio/MINIDORA-BETA/commit/161cfada6fe3631b986482a1644a6bfb036caf8f) passed 1,428 native requirement/regression turns and actual WebRun, but CoQA EM decreased to 0.4% (F1 0.9%, other scores unchanged). It remains on its separate verification branch. Its aggregate evidence is preserved in [finite grammar candidate](evidence/oracle-observation-20261223-finite-grammar-candidate). The session-scoped response contract implementation was developed from the verified main, not by adopting that candidate.

All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All scores remain unchanged from the verified main. Internal closures: CoQA 109/7,983, Multi-IF 1,235/13,447, COLLIE 0/2,080 (unchanged); internal closure is not correctness. Maximum attainable scores remain unmet. See [BENCHMARKS](BENCHMARKS.md).

R01–R13 remain OPEN; BETA_COMPLETE=false. Remaining major domains include open request/meaning acquisition and disambiguation, versioned multiple-reference ownership and cross-source discourse, productive reasoning and long-form document/creative planning, arbitrary semantic edits and multilingual realization. Current standing state covers existing parsed response-format predicates only; broader semantic standing instructions and more granular scoped lifetimes remain open.


### Versioned multiple-reference ownership and source synthesis (R02/R03/R04/R08/R09/R11/R12)

The reference registry separates the current working reference from up to 16 named reference owners, 8 retained versions per name, 32 retained versions total, and 2 MiB of retained source text. Each version owns its text, passage facts, event graph, discourse/reading index, cursor and accepted result archive. Selection is an explicit owner/version transition; a question to a particular version does not select it. A save of the working source moves its read state; a save under another name, update, or restoration creates a new version with a fresh reading state. Old versions remain intact until explicit deletion. Capacity rejection never evicts existing material. Clearing an active named reference detaches it rather than deleting it; an independent working reference can be reselected. Named reference raw material and accepted answers are distinct sources for analysis, comparison and composition, with precise version labels and duplicate resolved-owner rejection. Conflicting source observations are reported as competing claims, not a reconciled world fact. The user must explicitly quote each colon-delimited payload inside a composite workflow; unbounded payload clauses stay data, not commands. Registry acknowledgements preserve prior accepted content and do not consume temporary format-answer counts. State is session-local, not cross-process durable storage. HDS validates requested transition and source digests before state mutation.

The new functionality is bounded by explicit selectors and existing read/synthesis semantics. Arbitrary cross-source anaphora, open paraphrases, arbitrary requests, persistent storage and unrestricted prose remain incomplete. The initial independent fixture incorrectly required closure for conflicting source values; the corrected oracle checks both values, named provenance, unresolved status, and the explicit conflict. The compound fixture uses the existing fully quoted payload boundary.

Implementation `9762d4d75923047ddb631c4dc7136e933e125243`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51334533050): 1,502 independent requirement/regression turns, Linux, Windows, ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51334532943): public general-index, HTTPS and Windows-local jobs passed. [Independent fixed-oracle CI 51334653129](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51334653129) passed. Same fixed official datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All scores and internal closures (109/7,983; 1,235/13,447; 0/2,080) remain unchanged; maximum attainable scores remain unmet. Internal closure is not correctness.

R01–R13 remain OPEN; BETA_COMPLETE=false. Remaining domains: open request/meaning acquisition and disambiguation, cross-source discourse beyond explicit ownership, productive reasoning and long-form/creative document planning, arbitrary semantic edits, multilingual realization, semantic standing conditions and authorized durable state.

## Generalized source workflows and named artifact operations (2026-12-23 JST)

The source workflow partition preserves original data ownership. An explicitly sequenced request can start with independent actions, use completely quoted or standalone-line-fenced intermediate source operands, and finish with an unquoted source/question/structured-edit operand. The final unbounded operand owns the entire remaining input; apparent commands inside it are data (or, for an explicitly declared edit, the edit module's own operand syntax). Standalone-line fences are required: embedded backtick sequences cannot authorize a later action. Only a recognized source shell and an explicit outer transition license the supplemental partition; ordinary legacy single-source requests remain unchanged. Named reference, accepted named-reference answers and named draft selectors now work at the ordinary summary, rephrase, format and authoring entry, without changing the active reference or selecting the named draft. The artifact ticket binds the resolved owner/version and exact source digest. Expository document genres can integrate multiple exact source owners in the shared composition engine; source labels and competing observations are retained. Workflow dependencies bind named material saves/editions and the accepted source-answer archive, so an unresolved requested read cannot be silently substituted with an older answer set.

This does not infer arbitrary payload boundaries from unquoted prose: intermediate sources still need explicit closure, and the final unbounded source cannot be followed by executable requests. Named selectors are explicit, multi-source composition is currently expository, and underlying meaning and genre quality remain bounded. The test fixture initially expected the word "prerequisite"; the observed valid diagnostic was "preceding required action is unresolved". It was corrected to verify non-execution and the actual TASK_UNRESOLVED / TASK_BLOCKED states, not a particular wording. A subsequent boundary audit tightened fence closure and added an independent inline-backtick safety fixture.

Implementation [`2bb53febfbb2faf347d580fedb63323954290e1e`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2bb53febfbb2faf347d580fedb63323954290e1e). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51339197746): 1,528 independent requirement/regression turns; Linux, Windows, ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51339197733): live HTTPS and Windows-local passed; general-index-live failed twice (provider HTTP 202 rejected, as required by the existing response validation; fallback Wikipedia material was retrieved). [Earlier candidate live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51338092118) passed all jobs, and the final revision did not change WebRun code. General-index availability on the final revision remains unverified: this is a development integration, not a fully green release. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51339529182) passed all jobs with the same fixed official datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All official aggregate scores unchanged; internal closures: CoQA 109/7,983, Multi-IF 1,232/13,447 (previous 1,235), COLLIE 0/2,080. Internal closure is not correctness; maximum attainable scores remain unmet. The earlier candidate `0eddabd228f4cc4044967d8bb1e5efac6a37e259` passed 1,526 native turns and [its oracle run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51338441796) returned the same scores.

R01–R13 remain OPEN; BETA_COMPLETE=false. Remaining domains: open request/meaning acquisition and disambiguation, cross-source discourse and evidence selection, productive reasoning, long-form/creative document planning, arbitrary semantic edits, multilingual realization, semantic standing conditions and authorized durable state. Frozen systems unchanged.

## Cross-owner source questions and evidence retention (2026-12-23 JST)

The shared typed selector grammar now supports multi-source reading, including a retained reference or exact named reference revision and a current or named draft version. The same request is evaluated independently in a fresh index for each source, with no previous document cursor or implicit referent imported. No document body becomes a command or WebRun request. Each independently accepted answer is retained with the source statement, owner, revision and source digest; accepted reference records are appended to the source's own archive without changing its selected reference or read focus. A separate HDS decision binds the exact request, source identities/digests, per-source evidence and aggregate answer. Per-source mode requires all answers and provenance to be available; common-answer mode additionally requires identical answer surfaces across sources. This is agreement of returned answers, not proof of external truth or cross-source entity identity. Missing or conflicting values remain visible and unresolved; a missing selector or duplicate resolved owner is rejected before reading. A failed required multi-source read prevents a later workflow step from silently using its old accepted-answer archive. Standing output constraints cannot discard or transform source evidence.

Explicit source selection, bounded source indexes/retained answers and exact common-answer comparison are still required. The reader does not establish cross-document coreference, semantic equivalence of differently worded answers, or arbitrary multi-document inference. Reference answer archives remain session-local; drafts have no independent persistent reading archive. The initial candidate failed strict C17 compilation because of a misleadingly indented cleanup statement; the corrected candidate passed 1,549 turns and the final candidate added duplicate-owner, polarity and connected private-source isolation tests (1,556 turns).

Implementation [`9fc9e06d46b469d7719f4e10be59b5d06e3edff8`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/9fc9e06d46b469d7719f4e10be59b5d06e3edff8). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343453456): 1,556 independent requirement/regression turns; all Linux, Windows, ASan/UBSan/leak jobs passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343453487): all live general-index, HTTPS and Windows-local jobs passed. The previously reported general-index HTTP 202 failure of the preceding development integration also cleared on its [main CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51341159962); the [main native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51341159742) passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343640590): all three scoring jobs passed, with the same fixed public datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 input turns returned; zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All official aggregate scores and internal closures (109/7,983; 1,232/13,447; 0/2,080) remain unchanged; internal closure is not correctness. Maximum attainable scores remain unmet.

R01–R13 remain OPEN; BETA_COMPLETE=false. Next integrated construction: expose typed proposition roles/tense/modality/polarity and original source coordinates across reading, content material and authoring (rather than string-based event keys), preserving exact opaque spans, causality, owner identity and accepted evidence. Open request/meaning acquisition, broad inference, productive long-form and creative planning, semantic edits, multilingual realization, standing semantic conditions and authorized durable state remain incomplete. Frozen systems unchanged.

## Basic-language observation (2026-12-23 JST)

General comprehension work: explicit measurable quantities and dimensions, nominal enumeration, scoped short definite descriptions, local antecedents and possessed attributes, quote boundaries, explicit naming, accepted source-event participant continuity, multiple independent time/place/manner/tool coordinates, and asserted subject-controlled simultaneous motion actions. Repeated adjuncts are kept instead of invalidating the whole clause. Strict transformation refuses unlicensed multiple-role realization. Exact proof remains source-local; unresolved or conflicting claims are not promoted. Independent development examples (not held-out or official scores, substring checks plus the runtime's closure flag) improved from 19/43 to 34/43 on basic passages. A separate three-long-passage, 24-question diagnostic was only 1/24 on the discourse revision and 5/24 on the final revision. Long narrative parsing, contextual reference, compositional relations, broader instruction interpretation/retention, and unrestricted generation are still major gaps. No benchmark item, answer, or checker adaptation was used. BETA_COMPLETE=false.

The next construction boundary is source-wide meaning representation rather than additional isolated forms: complete matrix/subordinate proposition relations, independent adjunct coordinates, event and entity reference across sentences, and query intent mapped to the same graph. The source-reading work does not substitute for multi-turn instruction and free composition modules. [Observed results](BENCHMARKS.md#follow-up--basic-language-comprehension-and-nonexclusive-source-coordinates-2026-12-23-jst).

## Composed source proposition graphs and qualified event context (2026-12-23 JST)

The source graph now stages bounded finite proposition groups before publishing, supports recursively comma-delimited fronted relations and unambiguous atomic postposed relations, and preserves explicit causal, temporal, concurrent and concessive connections. Passive patients remain patients, including omitted agents. Multiple time/reason adjuncts coexist; literal endpoint spans and one source address survive multi-edge composition, material cloning, draft restoration and proof rendering. Ambiguous attachments, modal and reported premises are not promoted to actual edges. The stricter external-observation pair boundary is retained. Aspectual auxiliary-chain modifiers are preserved as qualified coordinates in observation and rewrite comparison, with bounded support for already/still/just; deictic fronted adjuncts and source-relative matrix context have improved. A raw follow-up question can recover the prior accepted event's corresponding participant role before legacy string substitution. This is a bounded English syntax/semantic extension, not unrestricted discourse, general anaphora or unrestricted authoring.

Development-only diagnostics (not independently held-out scores): the same author-created basic passage fixtures remain 34/43. The three-long-passage diagnostic improved 5/24 → 8/24, using the runtime closure flag and an expected substring; it still fails 16/24. This measures only the local development examples, not general accuracy. Official CoQA, Multi-IF and COLLIE were unchanged. The added 19 ordinary-entry tests establish specific functionality, not generalized performance. No official benchmark item, answer, or checker was consulted for implementation.

Implementation [`e246544b65eebae0f14b2dbd8166e676d1c57f4a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e246544b65eebae0f14b2dbd8166e676d1c57f4a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352877557): 1,603 independent requirement/regression turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352877523): general-index, HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352920042): all three jobs passed at the exact product revision, same fixed public datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 inputs returned; zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 1.0%; Multi-IF pooled four-metric mean 17.023895843592868%; COLLIE 102/2080 (4.903846153846154%). All official aggregate scores and internal closures (122/7,983; 1,232/13,447; 0/2,080) are unchanged. Closure is not correctness. Maximum attainable scores remain unmet.

R01–R13 remain OPEN, BETA_COMPLETE=false. The next integrated construction must address both source-language understanding and unconstrained content construction: transferable request/goal/constraint compilation, cross-sentence entity/reference selection, grounded proposition transformation, and discourse-level writing plans that can actually satisfy multiple simultaneous content and form requirements. The measured unchanged scores demonstrate current improvements have not yet generalized to the external evaluation scope. Do not treat adding more isolated patterns or accumulating regression cases as sufficient. Frozen systems unchanged.


## Scoped request compilation and complete-fact realization (2026-12-23 JST)

Outer form predicates may occur as fully recognized leading clauses, trailing conjunctions, comma/semicolon-separated conditions, or numeric artifact modifiers (e.g., a six-line poem). The parser combines them without scanning quoted source data as commands and caps recursive constraint partitioning. The existing content-owner parser retains the body, source, and prior-output boundaries. Exposition with explicit requested axes can now construct balanced sentence groups from all HDS-adopted facts, with verified alternative wordings and provenance retained in the proof; visible source labels are mandatory where sources are requested or retrieved. No fact may be deleted to satisfy a form condition. This is bounded English/Japanese request composition and explicit-axis content realization, not open semantic parsing, general multilingual generation, or unrestricted authoring.

The 19 new ordinary-entry examples cover control placement, compound/output form, complete fact preservation, contradictory counts, missing evidence, paraphrase and source/control ownership. The previous development-only short/basic reading and long-passage fixtures remain 34/43 and 8/24; these are not independently held-out benchmarks. The small Multi-IF gain (+0.005277390971617 percentage points) is confined to the first-turn aggregate. Second and third turns remain unchanged, with third-turn strict prompt compliance only 0.31496062992125984%. This does not demonstrate adequate multi-turn competence or general writing ability. Remaining high-priority gaps include open natural-language compilation beyond explicit forms, ordinary multi-turn requirement retention and amendment, long discourse, substantive open-topic content planning, fluency, arbitrary semantic revision and language coverage. R01–R13 remain OPEN; BETA_COMPLETE=false. No benchmark question, expected answer, or checker adaptation was used.

Implementation `2e04672d6130b2a0b18ccb318d064a31734b3951`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51355954718): 1,622 requirement/regression turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51355954730): general-index, HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51355996533): all three scoring jobs passed on the exact product revision. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 1.0%; Multi-IF pooled four-metric mean 17.029173234564485% (previous 17.023895843592868%); COLLIE 102/2080 (4.903846153846154%). Internal closures unchanged: 122/7,983; 1,232/13,447; 0/2,080. Maximum attainable scores remain unmet.


## Retained semantic authoring tasks and scoped conversation material (2026-12-23 JST)

An accepted authoring task now retains a typed writing plan, subject/axis product, selected coordinate values, original evidence and source provenance. The working draft and every saved version own their plan; the accepted answer has a distinct owner. Explicit topic substitutions, added/removed/replaced dimensions, audience changes, same-format requests and format revisions share the original semantic plan, acquire only newly requested coordinates, and commit only an HDS-adopted complete content/form candidate. A named archive viewed without selection is not an implicit working-version target. A multi-subject comparison represents up to four subjects, constrained to eight subject×axis coordinates; it never infers preference or a missing fact. Source synthesis reads retained coordinates rather than reparsing rendered labels. When a private session-only subject or explicit conversation scope is requested, the evidence is taken from active speaker assertions, labelled as statements and never sent to WebRun. Conflicting active statements remain unresolved; an earlier accepted document is not overwritten. A supplied topic's facts are not conflated with the public corpus. The explicit same-format wrapper can inherit only an accepted answer's response predicates for a fresh body, with explicitly changed axes replacing their prior values. Generated fictional scenes use a nested role selection so an expansion adds roles with stable participant assignment, and pure formatting first tries the accepted base.

54 new ordinary-entry requirement/regression checks passed. A separate author-created paired development diagnostic (39 turns in seven fresh sessions covering different subjects and operations) improved from 16/39 to 38/39 on the same corpus and checker, using closure flag, required/forbidden substrings, nonempty line counts and letter case. The Japanese expected literal was corrected from a noncontiguous paraphrase to the exact knowledge value and the same corrected checker was rerun on both revisions; no product code was adapted to this diagnostic. The unresolved request is direct display of the prior accepted answer after a rejected amendment. This is not a held-out or official benchmark. Previous basic reading and long-passage diagnostics remain 34/43 and 8/24. Official aggregate scores did not improve. Open language interpretation, long discourse and role/reference inference, free substantive content/creative planning, multi-turn constraint generalization beyond explicit continuation shells, unrestricted semantic edits and fluency remain major deficiencies. R01–R13 remain OPEN; BETA_COMPLETE=false. No official benchmark item, expected answer, or checker adaptation was used.

Implementation `a0981a10435c763edcca8604355b3445ddea7692`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51359592280): 1,676 requirement/regression turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51359592208): general-index, HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51359623334): all three scoring jobs passed on the exact product revision. All 23,510 inputs returned, zero API rejections, WebRun calls or transport errors in the fixed-oracle run. CoQA EM 0.5%, F1 1.0%; Multi-IF pooled four-metric mean 17.029173234564485%; COLLIE 102/2080 (4.903846153846154%). All aggregate scores and internal closures (122/7,983; 1,232/13,447; 0/2,080) are unchanged. Maximum attainable scores remain unmet.


## Source-local discourse roles and relation projections (2026-12-24 JST)

The reading graph now supports explicit spatial predicate projections, inverse containment with set-valued source evidence, source-local possessive and direct-object bindings, passive topic continuity, bounded terminal relatives with controlled complements, grammatically parallel nominal lists, present passive resultative attributes when lexically licensed, explicit per-unit prices and recurring time coordinates. The strict observed-source route does not adopt the relaxed relation views. Original source spans and scope/polarity remain attached; relation-view conflicts and ambiguous object references are rejected. The resultative projection is restricted to a present stated result and does not infer present state from past painting. Unanchored plural per-unit price statements are interpreted as stated rates, not live prices. These are bounded grammatical operations, not unrestricted understanding.

Implementation [`dbe6a1a8b09fd43aca4ed9f23b45e8690c9a2171`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/dbe6a1a8b09fd43aca4ed9f23b45e8690c9a2171). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51362926006): 1,709 requirement/regression turns, Linux, Windows, ASan/UBSan/leak jobs all passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51362925999): general-index, live HTTPS and Windows-local all passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51362968703): all three scoring jobs passed at the exact implementation revision. All 23,510 input turns returned, zero API rejections, runtime WebRun calls or transport errors in the fixed-oracle run. Unchanged: CoQA EM 0.5%, F1 1.0%; Multi-IF pooled four-metric mean 17.029173234564485%; COLLIE 102/2080 (4.903846153846154%). Internal closures CoQA 124/7,983 (previous 122), Multi-IF 1,232/13,447, COLLIE 0/2,080. Closure is not correctness. CoQA child-story EM fell 1.2 to 1.1, middle/high-school EM and F1 increased 0.6 to 0.7 and 1.1 to 1.2, respectively; the pooled scores did not improve.

The original author-created development diagnostics improved basic passages 34/43 → 35/43 and three long passages 8/24 → 11/24 using the same prompts, closure and expected-substring checker. They are development observations, not held-out scores. Some expected substrings presuppose a completed event where the passage only states intention, so these diagnostics alone are not acceptance criteria. 33 additional ordinary-entry controls passed. Fixed benchmark aggregate scores remain unchanged, showing that the new functions have not generalized sufficiently. Complex contextual possessive/subject references, arbitrary long-document event extraction and compositional reasoning, free substantive content generation, language coverage, multi-turn requirement retention and constrained semantic generation remain major gaps. The next work must increase coverage of whole capability domains, including source grounding when full parsing fails, and generalized content/form construction and retained constraint composition. No official benchmark item, answer or checker adaptation was used. R01–R13 remain OPEN; BETA_COMPLETE=false.

[Aggregate evidence and local diagnostic results](evidence/oracle-observation-20261224-discourse-roles).


## Original example and constrained prose construction (2026-12-24 JST)

Implementation [`b0af71526a7a2c85e79c98cccc76e40115495970`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b0af71526a7a2c85e79c98cccc76e40115495970). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51366545685): 1,736 requirement/regression turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51366545777): general-index, live HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51366590330): all three scoring jobs passed at the exact implementation revision. All 23,510 input turns returned, zero API rejections, runtime WebRun calls or transport errors during the fixed-oracle run. The fixed datasets, public checker revisions, ordinary API driver source, WEB=0, knowledge/vocabulary digests and evaluation policy were unchanged.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.029173234564485% | 17.031691291051548% |
| COLLIE | 102/2080 (4.903846153846154%) | 102/2080 (4.903846153846154%) |

Multi-IF improved by 0.002518056487063 percentage points overall; its first- and second-turn averages fell (23.186146927825433 → 23.170159717593624, 17.204337117267194 → 17.172822695737462), while the third-turn average rose (11.635666117470755 → 11.673476900120868). Strict prompt compliance fell 7.652264445601249% → 7.644827842641481%. Internal closures: CoQA 124/7,983 unchanged; Multi-IF 1,232/13,447 → 1,064/13,447, a reduction of 168; COLLIE 0/2,080 unchanged. Closure is not correctness, and the cause of the aggregate closure loss has not been isolated. These results do not establish overall improvement or a regression-free release. No official benchmark item, answer or checker adaptation was used.

27 additional ordinary API controls passed. A paired author-created development diagnostic (26 turns, including one deliberately impossible request and one rejected amendment) increased 1/26 → 26/26 using the same prompts and independent closure/count/literal/prior-surface checks; its evidence and rechecker are included. It is not held out and does not assess fluency, open-topic depth or general task success. The new construction remains bounded, with a narrow vocabulary of action and adjunct relations. The principal gaps remain semantic interpretation of unrestricted requests, coherent substantive prose spanning multiple sentences, source reasoning, general semantic amendments and retained constraints across turns. Maximum attainable scores and GPT-4-level natural-language dialogue requirements remain unmet. R01–R13 remain OPEN; BETA_COMPLETE=false.

[Aggregate evidence and local paired diagnostics](evidence/oracle-observation-20261224-prose-construction).


## Grounded topical prose and request ownership (2026-12-24 JST)

Automatic factual authoring now selects actual registered relation coordinates when the user delegates the choice of facets. The bounded ordered selection uses the requested subject, artifact scope and brief/full mode, rather than a per-topic template. For a previously unregistered subject, dictionary definition and configured WebRun acquisition remain independent sources. The ordinary public grounded-explanation acquisition is shared with authoring; all selected source statements are independently bound to their original claim and origin, then assembled and checked. Private conversation facts are selected through the session corpus and are never sent to WebRun. Unfulfilled or conflicting dimensions remain unresolved. The retained writing plan can reuse accepted coordinates in a later format or facet amendment; new-subject requests reselect automatic facets rather than copying the earlier topic's schema.

Positive nominal and polite request wrappers are compiled through the ordinary entry while preserving their object spans. An article determiner is normalized to an existing subject only when the fact store establishes that identity. Output lexical adjuncts must have a textual output owner, and explicitly relative clauses attached to the topic of an artifact are not detached as output conditions. An ambiguous deictic condition after a non-artifact clause is retained in the request and marked unresolved rather than silently accepted. The paired contract diagnostic establishes that prior parsing removed topic-relative clauses and incorrectly converted them into output constraints; the current revision keeps those original spans. It does not establish the cause of all previous closure losses. Ambiguous participial modifiers after an artifact topic, nominal Japanese forms beyond the supported shells, dictionary taxonomy beyond a definition, and arbitrary semantic amendments remain deficiencies.

Development-only: 36 added ordinary API/contract checks bring the native regression suite to 1,772 turns. Native local HTTP integration adds unregistered-topic paragraph and nominal authoring plus a private-query guard; the test service supplies three target-related statements and one unrelated statement, and checks actual selected statements and origins without sending private input. The author-created paired diagnostic (30 turns across diverse subjects, forms, private facts, contradictory requests and later corrections; same checker) improved 13/30 to 28/30. Two remaining checks are the Japanese nominal request for an explanatory document and the platypus classification literal ("mammal") not supplied by the definition output. These observations are not independent held-out performance or fluency scores. The original syntax-specific tests remain in the suite; none were removed. No official benchmark item, answer or checker adaptation was used.

Implementation [`a08b859f6f583a099b1c909618505f4f24657e8a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a08b859f6f583a099b1c909618505f4f24657e8a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51370171719): 1,772 requirement/regression dialogue turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51370171797): general-index, live HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51370208880): all three scoring jobs passed at the exact implementation revision. All 23,510 input turns returned, zero API rejections, runtime WebRun calls or transport errors during the fixed-oracle run. Dataset hashes, public checker revisions, ordinary API driver source, WEB=0, knowledge/vocabulary hashes and evaluation policy were retained; the linked driver binary hash changed with the implementation as expected. Local ASan/UBSan also passed with leak detection disabled because of a host ptrace limitation; leak-enabled verification is from CI.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.031691291051548% | 17.03480947003502% |
| COLLIE | 102/2080 (4.903846153846154%) | 102/2080 (4.903846153846154%) |

Multi-IF pooled change: +0.003118178983 percentage points. First-/second-/third-turn means: 23.170159717593624 → 23.186146927825433; 17.172822695737462 → 17.172822695737462; 11.673476900120868 → 11.673476900120868. Strict prompt compliance: 7.644827842641481% → 7.644827842641481%. Internal closures: coqa 124 → 124/7,983; multi-if 1,064 → 1,064/13,447; collie 0 → 0/2,080. Internal closure is not correctness. The paired ownership diagnostic demonstrates a parsing defect in the earlier revision, but it does not isolate the cause of the entire prior closure loss. No official benchmark item, answer or checker adaptation was used; the values remain far from the required capability level. R01–R13 remain OPEN; BETA_COMPLETE=false.

Remaining high-priority system work: transfer language understanding beyond the finite request shells, parse source-versus-output modifier ownership from grammatical and semantic attachment (including unresolved participial clauses), preserve ordinary multi-turn requirements independently of their explicit format, increase valid source proposition construction and relation inference, and generalize substantive composition, taxonomy, semantic editing and discourse fluency. Do not use additional examples or rising scores alone as a substitute for request fulfillment. Frozen implementations unchanged.

[Aggregate evidence and local paired diagnostics](evidence/oracle-observation-20261224-grounded-prose).


## Compositional lexical and nested output constraints (2026-12-24 JST)

The new free-content compiler admits fully parsed independent lexical and cardinality requirements: real-word spelling from the existing dictionary, letter positions, per-word length, word positions, include/exclude lists, sentence counts, per-sentence word ranges, paragraph boundaries and requested ending clauses. A grammar with typed lexical roles constructs finite candidate sentences; a separate serialized-output verification checks the actual constraints. The ordinary HDS document-adoption boundary receives a verified candidate; previous content, named source and standing-output requirements are not bypassed. A previously parsed output predicate is checked separately. Elliptical quantification of an immediate plural structural unit (e.g. “sentences, each with …”) now owns that nested condition rather than detaching it as a whole-response count. Existing tests remain and 14 novel ordinary-entry controls pass. This does not establish fluent, coherent long passages: the grammar can produce awkward sentences, the search is bounded, arbitrary lexical operands and public-renderer conjunction syntax remain incomplete, and new positional predicates are not yet retained across general multi-turn amendments. The exact official results show the gap: nine COLLIE groups receive no credit, and CoQA/Multi-IF have not improved.

Implementation [`cd7e15a29d536eb4ea683de48a3d65777e0adc7c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/cd7e15a29d536eb4ea683de48a3d65777e0adc7c). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51379638035): 1,786 ordinary dialogue requirement/regression turns; Linux, Windows and ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51379638016): general-index, live HTTPS and Windows-local passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51379508982): all three jobs passed on this exact product revision. All 23,510 input turns returned; zero API rejections, runtime WebRun calls or transport errors. Public dataset/checker versions, knowledge and vocabulary hashes, WEB=0, ordinary API driver source and score adapters are unchanged. The oracle workflow adds only printing already-computed aggregate groups; no checker logic or response is changed.

| Evaluation | Previous main | This revision |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.03480947003502% |
| COLLIE | 102/2080 (4.903846153846154%) | 370/2080 (17.78846153846154%) |

COLLIE rose by 268 passed cases (+12.884615384615385 percentage points), with c01 100/100, c04 113/113, c07 155/267 and c08 2/36. The other nine group categories are still zero. Internal closures: CoQA 124/7,983; Multi-IF 1,064/13,447; COLLIE 368/2,080 (previous 0). All Multi-IF turn/aggregate metrics are unchanged; both CoQA aggregate metrics are unchanged. Internal closure is not correctness. No individual official answer was used for construction and no scoring logic changed.

The immediate construction target is now explicitly benchmark-requirement-driven: implement the capabilities represented by the fixed benchmarks and raise their achieved scores towards the attainable CoQA ceiling and 100% Multi-IF/COLLIE. This is a development phase gate, not a substitute for the overall free-dialogue and writing product requirement. The attainable CoQA ceiling has not yet been measured. The current scores are insufficient; BETA_COMPLETE=false, R01–R13 OPEN.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-compositional-constraints).


## Follow-up — Enumerated and quantified compositional constraints (2026-12-24 JST)

Implementation [`b67e52ffcb9ad8c4b655c448d0a656d521f83cc1`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b67e52ffcb9ad8c4b655c448d0a656d521f83cc1). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51382021559): Linux, Windows, ASan/UBSan/leak checks passed; 1,796 native dialogue requirement/regression turns. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51382013998) scored all 23,510 ordinary API input turns, zero rejections, transport errors or runtime WebRun calls; all three jobs passed. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51382021547): all three jobs passed on retry; the first general-index run failed with HTTP 200 invalid search response, while the identical source tree with audit workflow passed its live checks. Datasets, upstream checkers, ordinary API driver source, knowledge and vocabulary, WEB=0 and evaluation policy retained.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.03480947003502% |
| COLLIE | 370/2080 (17.78846153846154%) | 1781/2080 (85.625%) |

COLLIE +1,411 cases, +67.83653846153846 percentage points; 299 remain. Six groups are complete: c01 100/100, c04 113/113, c06a 108/108, c08 36/36, c09 274/274, c10 286/286. Remaining: c02 63/98, c03 6/7, c05 185/279, c07 195/267, c11 54/55, c12 212/229, c14 149/228. No group aggregate fell. Internal closures: CoQA 124, Multi-IF 1064, COLLIE 1782. Closure does not establish correctness.

The [redacted public requirement-shape audit](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51380554012) and upstream public constraint renderer specify enumerated clauses, ordered positions and respective values, exact/minimum cardinality, nested sentence word lengths/counts, paragraph minimum sentence counts and literal sentence endings. The runtime now compiles these operations compositionally, including quoted operand preservation and backwards grammar viability followed by forward candidate construction and independently verifying the serialized output. Ten added author-created API tests pass; no benchmark answer or checker change. This is a broad capability gain under the official requirements, not general prose quality validation. Dictionary coverage, grammatical positional feasibility, arbitrary literals, quote and punctuation handling, and unconstrained search limits remain gaps. CoQA and Multi-IF require substantial additional reading and retained multi-language constraint capabilities. The CoQA attainable ceiling is not established; Multi-IF/COLLIE 100% targets are not met. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-enumerated-constraints).



## Follow-up — Expanded independent spelling, grammar and reading spans (2026-12-24 JST)

Implementation [`734758740aa1c9141dddc9761645ef9e8661be8a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/734758740aa1c9141dddc9761645ef9e8661be8a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384422563) Linux, Windows and ASan/UBSan/leak passed; 1,803 local native dialogue turns. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384422463) all jobs passed on retry; initial live HTTPS returned HTTP 403 and connection failure. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384434193): all three jobs passed, 23,510 ordinary API input turns returned, no rejection, transport error or runtime WebRun. Public datasets/checkers, driver source, prior knowledge/vocabulary/lexical data hashes, WEB=0 and scoring policy retained. Supplemental independent spelling inventory digest is pinned in the oracle compilation step.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.9% |
| CoQA F1 | 1.0% | 1.5% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.03480947003502% |
| COLLIE | 1781/2080 (85.625%) | 2040/2080 (98.07692307692308%) |

COLLIE +259 cases (+12.45192307692308 percentage points). Seven groups complete (c01, c03, c04, c06a, c08, c09, c10). Remaining 40: c02 89/98, c05 269/279, c07 266/267, c11 54/55, c12 212/229, c14 226/228. No group aggregate decreased. CoQA all five in-domain source groups improve or maintain both metrics. Internal closure CoQA 172/7983 (was 124), Multi-IF 1064/13447, COLLIE 2041/2080 (was 1782). Internal closure is not correctness.

A separately sourced, public-domain ENABLE2K spelling inventory (April 2000, predates public COLLIE benchmark), all 173,528 lowercase alphabetic entries with reversible front coding, adds the missing broad word resource independent of any benchmark examples. Existing base-word search is preserved; independent inventory and lexically licensed inflections extend coverage. The previous finite grammar is tried first; additional grammatical edges support tense, modals, pronouns, prepositions, number and clause structures. Where the user expressly delegates topic and asks for arbitrary terms, a grammatical coordinated mention sentence may realize those terms without asserting their meanings. Quoted sentence endings and nested paragraph cardinality are verified on the serialized passage. Source-local read span completion aligns typed interrogative and lexical coordinates against user-provided clauses; source provenance is retained and pre-existing conflict/blocking paths are not bypassed. Seven author-created controls added, none removed. No item-specific answer mapping or scoring modifications. Limitations: constrained output may still sound awkward; independent official tokenizer differs from internal span model; multi-turn and multilingual instruction persistence remains inadequate; source extraction still narrow and is not a full semantic reader. CoQA attainable ceiling not established, Multi-IF and COLLIE maximum targets not met. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-expanded-lexical-reading).

## Follow-up — Rich output contracts and expanded spelling coverage (2026-12-24 JST)

Implementation [`7697022fd3b198ca82b8bc2e5b5b3210734c5b92`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7697022fd3b198ca82b8bc2e5b5b3210734c5b92). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51387506832) Linux, Windows, sanitizers and leak checks passed; 1,803 existing dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51387506634) all three jobs passed. [Official fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51387572545) all jobs passed, 23,510 ordinary input turns returned, zero rejected, transport errors or runtime WebRun. Dataset, checker, prior vocabulary, knowledge and lexicon pins retained; supplemental spelling resource hashes checked.

| Official evaluation | Previous | Current | Target |
|---|---:|---:|---:|
| CoQA EM | 0.9% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.5% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.05255957694054% | 100% |
| COLLIE | 2040/2080 (98.07692307692308%) | 2049/2080 (98.50961538461539%) | 100% |

CoQA theoretical ceilings are exact per-turn maxima averaged over all 7,983 dev turns, separately for EM and F1, under the pinned official leave-one-out scoring rule. For multiple references the objective is ((n-1)*maximum + second maximum)/n; EM follows normalized reference multiplicity, and F1 is optimized over reference pairs and candidate token length by sorting additive overlap marginals. An isolated post-scoring script emits only aggregate ceilings, never candidate strings or per-turn scores. The calculation was cross-checked via exhaustive synthetic inputs against the unmodified checker.

COLLIE: eight groups complete (c01, c02, c03, c04, c06a, c08, c09, c10). Remaining 31: c05 269/279, c07 266/267, c11 54/55, c12 212/229, c14 226/228. No official aggregate group metric decreased across the three evaluations. Multi-IF pooled prompt-strict 7.652264445601249%, third-turn prompt-strict 0.3374578177727784%; improvement is small. Internal closure (not correctness): CoQA 221/7983, Multi-IF 1047/13447 (previous 1064; decreased while official scores increased), COLLIE 2050/2080.

Capabilities: multi-turn formatting constraints for titles, Markdown highlight, keyword lists, word frequencies, word-count bounds and terminal phrase; the output verifier measures rendered surfaces. Expanded lexical spelling inventory adds 90,005 distinct alphabetic entries from the independently sourced public-domain YAWL 0.2 (April 2000), after ENABLE2K, with case projection for explicit positions. Grammar extends coordinated mentions, repeated operands and search range. Reading adds irregular word morphology, explicit person/description spans and fronted causal clauses. An experimental polar fallback was removed after native tests detected incorrect inference of completed action from intent; the established conflict handling is preserved. No item-level answer data embedded and no checker modification. Limitations: title/highlight realization and multilingual/multi-turn instruction following are incomplete; source-local reading remains far below theoretical ceiling; 31 COLLIE constraints remain. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-rich-contracts).

## Follow-up — Literal positions and source actions (2026-12-24 JST)

Intermediate implementation [`0edef8bfbbc8a059c6cded77614475cce8d85658`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/0edef8bfbbc8a059c6cded77614475cce8d85658): [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51389598061) passed; [official fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51389700969) passed all three jobs; [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51389598309) two jobs passed, general-index live failed with HTTP 202 and invalid HTTP 200 provider responses, retry queued when subsequent revision was tested. This intermediate was not separately adopted on main.

Adopted implementation [`ef61af86c057906b6245c2e704784266cb0b4a3f`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ef61af86c057906b6245c2e704784266cb0b4a3f). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51391537249) Linux, Windows and sanitizers passed; 1,815 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51391536992) all three jobs passed. [Official fixed oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51391727881) all jobs passed; 23,510 ordinary API turns returned, zero rejects, transport errors and runtime WebRun. Datasets, checkers, knowledge, vocabulary, spelling inventory and lexical hashes retained.

| Official evaluation | Previous main | Intermediate | Adopted | Target |
|---|---:|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.05255957694054% | 17.05255957694054% | 100% |
| COLLIE | 2049/2080 (98.50961538461539%) | 2065/2080 (99.27884615384616%) | 2076/2080 (99.8076923076923%) | 100% |

COLLIE +27 cases compared with previous main (+1.29807692307691 percentage points). Ten groups complete; remaining four in c11 54/55, c12 228/229, c14 226/228. Both iterations maintain every official group score. Internal closure: CoQA 226/7983 (previous 221), Multi-IF 1047/13447 (unchanged), COLLIE 2077/2080 (previous 2050). Internal closure is not correctness.

Capabilities: exact lexical position and mention rendering including decimal/grouped numeric tokens, abbreviations and Unicode; multi-sentence terminal literals; compound sentence generation with bounded clause composition; smart apostrophe ownership; independent serialized lexical checks; cumulative title, emphasis, ending and word-count control, with localization of confirmed system provenance labels where necessary. Reading adds complete polar proposition matching with strict coordinate conservation, then explicit actor/action and entity-description span matching and focused proper-noun continuation. Tests include novel synthetic numerical, lexical, source and multi-turn requests; public benchmark item answers are not embedded. Scores indicate that the reading and multi-turn work has not yet raised CoQA or Multi-IF; major deficiencies remain. Aggregate unresolved input structure diagnostics report no individual data or reference strings. Sources and checkers unchanged. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-literal-positions-actions).

## Follow-up — Structured contracts and narrative actors (2026-12-24 JST)

Adopted implementation [`fbc55b872fbf5ce7dde29270dc41db07eabbe642`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/fbc55b872fbf5ce7dde29270dc41db07eabbe642). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51394350535) Linux, Windows and sanitizers all passed; 1,820 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51394350579) all three jobs passed. [Official fixed oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51394362670) all three jobs passed; all 23,510 ordinary API turns returned, zero rejects, transport errors and runtime WebRun.

| Official evaluation | Previous main | Adopted | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.05255957694054% | 100% |
| COLLIE | 2076/2080 (99.8076923076923%) | 2077/2080 (99.85576923076923%) | 100% |

Every official group metric retained; c11 55/55 (+1), c12 228/229, c14 226/228. Internal closure: CoQA 226/7983, Multi-IF 1047/13447, COLLIE 2078/2080. Internal closure is not correctness. Capabilities: independently verified numbered sections with nonempty bodies, terminal postscript and indexed paragraph first-word control; bounded nested literal parsing and long word-count clause composition; explicit dominant narrative actor inference with ambiguity rejection and exact subject/action alignment. The fixed oracle results show progress in COLLIE only; CoQA and Multi-IF remain substantially below their targets. No benchmark item solutions or checker modifications. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-structured-contracts).

## Follow-up — Multilingual lexical maps and stable sentence boundaries (2026-12-24 JST)

Adopted implementation [`de87231dcb74641aa71ab21a24af5e49a09660e5`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/de87231dcb74641aa71ab21a24af5e49a09660e5). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51398492780) Linux, Windows and sanitizer jobs all passed; 1,836 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51398492751) all three jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51398566180) all three jobs passed, 23,510 ordinary API turns returned without rejects or transport errors.

| Official evaluation | Previous main | Adopted | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.05255957694054% | 100% |
| COLLIE | 2077/2080 (99.85576923076923%) | 2078/2080 (99.90384615384616%) | 100% |

All prior official aggregate group scores are retained. COLLIE c12 229/229, c14 226/228; eleven groups complete. CoQA internal closure 226/7983, Multi-IF 1047/13447, COLLIE 2078/2080. Internal closure is not correctness. A preceding candidate [`d177ff0`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/d177ff0df938db43e6d0ef7a58ad735f31b48045) increased Multi-IF pooled overall to 17.055557116925264%, but decreased some strict metrics and Russian-language metrics; it was not adopted. The regression-causing broad segmentation/contract routing was narrowed.

Capabilities: seven independently sourced [Open Multilingual Wordnet lexical maps](data/multilingual-lexicon-NOTICE.md) provide language-specific concept lookup and word translation for French, Italian, Portuguese, Spanish, Russian, Hindi and Chinese, including explicit source language and sense ambiguity; missing equivalents are stated, not invented. The maps are lazy-loaded, native C17, and not models. This does not establish unrestricted multilingual generation. Source reading adds exact actor, morphological verb, particle and adjunct constraints for object gaps, preserving ambiguity. Generation preserves sentence boundaries for potentially abbreviated terminal words. The fixed oracle shows progress in COLLIE only. No item-level benchmark answers or checker modifications; aggregate diagnostics are separate from grading. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-multilingual-lexicon).

## Follow-up — Typed nested sentences and independent response representation (2026-12-24 JST)

Adopted implementation [`143cc1a185054da9be4a1c661f8c691129d90853`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/143cc1a185054da9be4a1c661f8c691129d90853). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51400060942) Linux, Windows and sanitizer jobs all passed; 1,843 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51400061041) all three jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51400106717) all three jobs passed; 23,510 ordinary API turns returned without rejects or transport errors.

| Official evaluation | Previous main | Adopted | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.182093861245416% | 100% |
| COLLIE | 2078/2080 (99.90384615384616%) | 2078/2080 (99.90384615384616%) | 100% |

Every official aggregate group metric retained. Multi-IF pooled prompt strict 7.808433107756377%, instruction strict 26.223885251013407%; English pooled four-metric mean 14.815148328717816% (previous 14.186365484285657%). Third-turn strict remains 0.3374578177727784%. Internal closure: CoQA 226/7983, Multi-IF 1047/13447, COLLIE 2079/2080. Internal closure is not correctness. Two COLLIE c14 cases remain officially incorrect; one now has a generated candidate.

Capabilities: independent response-format decisions can serialize an honest unresolved status (e.g. JSON or quotation) without promoting it to a successful content result, accepting fabricated facts or storing a diagnostic as a factual source. Typed literal grammar prefers structurally complete quoted sentences when the literal-list meaning is ambiguous, preserving original operand bytes and rejecting equal-ranked alternatives. Grounded reading extends finite present and past polarity, explicit negation and class-constrained object gaps. A regression involving polysemous nouns was detected and fixed by requiring compatibility of all source noun senses or explicit lexical class coordinates; no benchmark item solution or checker modification. Multi-IF improvement is primarily first-turn English formatting, not general multilingual content completion. CoQA remains far below its target. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-typed-sentences).

## Follow-up — localized lexical semantics and clause projection (2026-12-24 JST)

Adopted implementation [`a9764f37a9698a8a3a8e209587753c4b86d1afed`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a9764f37a9698a8a3a8e209587753c4b86d1afed). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51403452439): Linux, Windows, ASan/UBSan/leak jobs passed; 1,861 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51403452350) all three jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51403501014) all three scoring jobs passed; 23,510 ordinary API turns returned with no API rejection or transport error.

| Metric | Previous adopted | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.182093861245416% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 (99.90384615384616%) | 2078/2080 (99.90384615384616%) | 100% |

All prior official aggregate group metrics retained. Multi-IF strict prompt 7.845616122555217%, strict instruction 26.24571250389772%; third-turn strict unchanged at 0.3374578177727784%. Internal closure unchanged at CoQA 226/7983, Multi-IF 1047/13447, COLLIE 2079/2080. Internal closure is not correctness. CoQA first questions close only 33/500; the remaining deficiency is primarily reading and grounding, not only conversation carryover. COLLIE c14 remains 226/228.

Seven-language lexical noun queries use independently installed Open Multilingual WordNet concept relationships, with localized labels/classifications; localized request/format parsing was extended in selected languages. Unresolved response format is retained separately from accepted meaning and only explicit additive edits can reuse it. Quote attribution and independently delimited conjunction/relative clauses preserve original source provenance. The initial candidate [edca7f0](https://github.com/gatchimuchio/MINIDORA-BETA/commit/edca7f089cbacaf56fa57946bd8fec83770e511b) scored 17.213458145826937% Multi-IF but regressed a Russian loose metric and had a live-build test dependent on uncontrolled provider output; it was not adopted. The subsequent revision narrowed Russian parsing and made the offline representation regression explicitly offline; existing live transport tests remain. CoQA capability tests pass but no official improvement is established. No test items/answers embedded and no checker or input adapter changes. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate execution and group evidence](evidence/oracle-observation-20261224-clause-projection).

## Follow-up — source-bound lexical paraphrase and identity (2026-12-24 JST)

Adopted implementation [`00d01f0bfb0c06e5bfc7981b75ccca4de06d1f6c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/00d01f0bfb0c06e5bfc7981b75ccca4de06d1f6c). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51405533666): Linux, Windows and sanitizers passed; 1,867 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51405533706) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51405576475) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.1% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.8% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

All official aggregate group metrics retained. CoQA internal closure 235/7983 (+9), which is not correctness. Multi-IF and COLLIE official scores unchanged. All 23,510 API inputs returned without rejection or transport error. A separate [route observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51404413148) on previous main found 7,062 no-evidence routes among 7,628 reading turns and 4,290 frames across 500 source graphs. Therefore the priority is relation grounding and question interpretation, not only context retention.

The new source-bound fallback requires an explicit participant, unique shared verb sense, bounded noun-class and modifier alignment, unique name fragment resolution, and original source spans; it supports explicit naming and possessive identity requests. Approximate polar inference is excluded. HDS receives the lexical evidence rather than a fabricated answer. No benchmark items or answers embedded, no checker modification. Targets remain unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-paraphrase/aggregate.json).

## Follow-up — source-bound interrogative slot retrieval (2026-12-24 JST)

Adopted implementation [`6070a28992915f497a0246c3bdf0a4a72f88b96a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6070a28992915f497a0246c3bdf0a4a72f88b96a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51406982597): all Linux, Windows and sanitizer jobs passed; 1,873 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51406982600) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51407021477) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.1% | 1.1% | 98.4373042715771% |
| CoQA F1 | 1.8% | 1.8% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

All official aggregate group metrics retained; official scores did not improve. CoQA internal closure 237/7983 (+2), which is not correctness. All 23,510 API inputs returned without rejection or transport error. New independently exercised capability: question slot compilation into participant, finite predicate, explicit suffix role constraints and typed answer gap, with ordered nominal modifier alignment, attested lexical relationships, observed source frames and conflict handling. No nearest-sentence or unsupported answer fabrication. The score demonstrates that additional source reading coverage remains necessary; polar proof and broader source parsing are priorities. No benchmark items or answers embedded, no checker modification. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-slots/aggregate.json).

## Follow-up — source attributes, independent clauses and auxiliary-chain reading (2026-12-24 JST)

Adopted implementation [`d9f93fcbb10297d8cc7fd28835dd03c8b4ee2d57`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/d9f93fcbb10297d8cc7fd28835dd03c8b4ee2d57). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410039037): Linux, Windows and sanitizer jobs passed; 1,900 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410039060) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410081094) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.1% | 1.3% | 98.4373042715771% |
| CoQA F1 | 1.8% | 2.1% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained. CoQA internal closure 274/7983 (+37), which is not correctness. All 23,510 ordinary API inputs returned without rejection or transport error. The cumulative capabilities include explicit polar proposition matching, source-bound attributes (nominal color, age, name, profession), independent clause and adjacent unambiguous pronoun projection, quantity/reason spans, bounded accepted-answer follow-up context, and tense/aspect/voice-specific auxiliary chains with typed calendar-value extraction. The separately developed local candidate db8bac583bc7ad10ff6f4e86328e3d98f72dd503 was integrated into the current code and reverified rather than treated as a current score.

Intermediate polar candidate [`1c06a2e7c0ea0629dbc5d5f63ad516599075bfc7`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1c06a2e7c0ea0629dbc5d5f63ad516599075bfc7) had unchanged official scores; native CI passed, one real general-index request timed out. A separate question-mention candidate [`458c6d00a2797036ee7c488598785e2334ba8194`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/458c6d00a2797036ee7c488598785e2334ba8194) had CoQA EM 1.0% and F1 1.8%, with children-stories EM 1.8% versus 1.9% on previous main. It was rejected despite passing native/actual-web CI. Its unresolved-question mention and template changes were excluded from the adopted revision. No benchmark items or answers embedded, no checker modification. Targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-attributes-aux/aggregate.json).

## Follow-up — nominal property questions and calendar roles (2026-12-24 JST)

Adopted implementation [`61d335252ef4e00d45b4e89be6a1c91a4420272d`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/61d335252ef4e00d45b4e89be6a1c91a4420272d). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410892326): Linux, Windows and sanitizer jobs passed; 1,904 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410892363) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410927907) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.3% | 1.3% | 98.4373042715771% |
| CoQA F1 | 2.1% | 2.1% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained. Children-stories EM 2.4% → 2.5%; CoQA internal closure 275/7983 (+1, not correctness). Overall scores remain unchanged. All 23,510 ordinary API inputs returned without rejection or transport error. Explicit property-of constructs, question/source nominal descriptions with ordered extra source modifiers, and calendar year/month/day subfields in source time adjuncts now have independent source-bound routes and regression fixtures. No benchmark items or answers embedded and no checker modification. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-calendar-roles/aggregate.json).

## Follow-up — source pronoun coordinates and quoted dialogue roles (2026-12-24 JST)

Adopted implementation [`e632a4c5468b09ea3825686b0ee4d3a88a1c0f0c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e632a4c5468b09ea3825686b0ee4d3a88a1c0f0c). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51412404678): Linux, Windows and sanitizer jobs passed; 1,917 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51412404706) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51412440037) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.3% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.1% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained. CoQA internal closure 286/7983 (+11, not correctness). All 23,510 ordinary API inputs returned without rejection or transport error. Matching source and question pronouns can now anchor a clause without fabricating the identity of its subject. Quote-aware speech attribution connects explicit speakers, recipients and contiguous spoken content, including curly quotes; conflicting coordinates and negative assertions retain conservative boundaries. No benchmark items or answers embedded and no checker modification. The absolute CoQA score remains far below target; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-pronoun-quote/aggregate.json).

## Follow-up — source role composition and lexical predicates (2026-12-24 JST)

Adopted implementation [`4f65355a661efe3e64c69a1b4d77997711f94de5`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4f65355a661efe3e64c69a1b4d77997711f94de5). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51414120319): Linux, Windows and sanitizer jobs passed; 1,924 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51414120369) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51414161550) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained; mid-high school F1 1.9% → 2.0%. CoQA internal closure 288/7983 (+2, not correctness). All 23,510 ordinary API inputs returned without rejection or transport error. Source-frame role composition binds explicit actor, recipient, theme, time, origin, destination and other arguments without order dependence on a single parse. Attested shared lexical predicates can recover source spans when the ordinary graph cannot parse the full clause. Confirmed lexical category entailment supports argument alignment, not fabricated source properties. Existing runtime routes still have coverage and role-attribution deficiencies. No benchmark items or answers embedded and no checker modification. Targets substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-role-composition/aggregate.json).

## Follow-up — temporal clauses and question referents (2026-12-24 JST)

Adopted implementation [`f1bdd2ab95840c89a32426a9c235fba7cd69c9ef`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f1bdd2ab95840c89a32426a9c235fba7cd69c9ef). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51415507713): Linux, Windows and sanitizer jobs passed; 1,937 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51415507664) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51415548841) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained; news EM 0.7% → 0.8%. CoQA internal closure 291/7983 (+3, not correctness). All 23,510 ordinary API inputs returned without rejection or transport error. Composite-clause projection and explicit finite past temporal linkage license independent event extraction and reversal of before/after relations. An immediately preceding unanswered question can retain its explicit unique named referent without asserting its queried proposition; the subsequent question must find independent source evidence. Competing named or human participants block that fallback. No benchmark items or answers embedded and no checker modification. Targets substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-temporal-context/aggregate.json).

## Follow-up — directional quote boundaries and parallel literal lists (2026-12-24 JST)

Adopted implementation [`7921624092277791a4d7c33358a37a4fa20b7cf9`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7921624092277791a4d7c33358a37a4fa20b7cf9). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51416933263): Linux, Windows and sanitizer jobs passed; 1,940 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51416933279) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51416974924) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | **2080/2080 (100%)** | 2080/2080 |

COLLIE passes all 2,080 official instances, all categories, with the unchanged public checker and normal API. Every other official aggregate group metric retained. All 23,510 ordinary API inputs returned without rejection or transport error. Quoted literal list parsing now distinguishes directional opening/closing quote boundaries and preserves parallel operand cardinality without requiring repeated explicit paragraph counts. Supplied literal punctuation is retained and is not required to be a grammatical standalone sentence. An initial broader alternative-tokenization candidate regressed on c14 (1,869/2,080 overall) and was discarded; the adopted bounded alternative path retains already valid greedy parses except for structurally collapsed single-operand parallel lists. No benchmark items or answers embedded and no checker modification. COLLIE target met; CoQA and Multi-IF targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-directional-quote-list/aggregate.json).

## Follow-up — Japanese canonical semantic coordinates (2026-12-24 JST)

Adopted implementation [`2afb69a89807588027442f099b2ba4121694a986`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2afb69a89807588027442f099b2ba4121694a986). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51424435883): Linux, Windows and leak-enabled sanitizer jobs passed; 1,940 dialogue turns plus canonical-key and legacy-TSV assertions. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51424435826): all jobs passed after retrying only the live-HTTPS job that initially received HTTP 200 with an invalid search response. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51424484456): all three jobs passed on the exact implementation.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2080/2080 | **2080/2080 (100%)** | 2080/2080 |

All official aggregate groups were retained; all 23,510 ordinary API inputs returned without rejection or transport error. The migration establishes Japanese canonical keys for the registered relations, event predicates, state families and relational terms, connects their existing consumers, and preserves the legacy custom bilingual fact-key and memory contracts. The English lexical adapter and original source spans are retained. The full general-purpose Japanese semantic pipeline is not complete: the English document graph still performs English lemma/span alignment. [Audit and remaining work](JAPANESE_BASIS.md). No benchmark items or answers embedded, no checker modifications. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/japanese-canonical-20261224/aggregate.json).

## Follow-up — Japanese canonical discourse and role extraction (2026-12-24 JST)

Adopted implementation [`4be360be28572cdfcd85ec6de86af2b52f0235f7`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4be360be28572cdfcd85ec6de86af2b52f0235f7), based on the Japanese canonical key migration. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51428407286) passed Linux, Windows and sanitizers; 1,992 local dialogue turns passed. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51428407318) passed all jobs. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51428449825) passed all three scoring jobs on the exact revision.

| Metric | Previous main | Adopted revision | Target |
| --- | ---: | ---: | ---: |
| CoQA EM | 1.4% | 1.6% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.5% | 99.57025394870787% |
| Multi-IF pooled average | 17.2116% | 17.2610% | 100% |
| COLLIE | 100% | 100% (2,080/2,080) | 100% |

All official subgroup metrics retained or increased relative to previous main; all 23,510 normal API inputs returned without transport errors or rejection. Reading now retains accepted polar and adjunct question context, handles interrogative contractions, extracts typed subjects, distinguishes noun-phrase heads from attached prepositional modifiers, and composes independently observed predicate/participant roles. Explicit source conditions and contradictions are retained. Multi-IF gains reflect general constraint parsing and composition. General WebRun attempts an independent public RSS provider if its primary HTML provider fails or returns no results. The Japanese canonical keys and legacy bilingual contracts remain intact. No benchmark items or answers embedded; unchanged official checkers; no external AI. COLLIE target retained; CoQA and Multi-IF targets remain substantially unmet. R01–R13 OPEN; BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-japanese-discourse/aggregate.json).

## Follow-up — Question-directed clause and polar role reanalysis (2026-12-24 JST)

Adopted implementation [`02f9f3d1651c32401236c9e1f674a2c50c97f694`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/02f9f3d1651c32401236c9e1f674a2c50c97f694). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51429980768) passed Linux, Windows and sanitizers; 1,992 local dialogue turns and direct role-reanalysis assertions passed. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51429980660) and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51430025335) passed all jobs.

| Metric | Previous main | Adopted revision | Target |
| --- | ---: | ---: | ---: |
| CoQA EM | 1.6% | 1.6% | 98.4373042715771% |
| CoQA F1 | 2.5% | 2.5% | 99.57025394870787% |
| Multi-IF pooled average | 17.2610% | 17.2610% | 100% |
| COLLIE | 100% | 100% (2,080/2,080) | 100% |

CoQA children's stories EM 3.4% → 3.5%, F1 4.7% → 4.8%; internal closure 344 → 345. No other aggregate group metric decreased. All 23,510 normal API inputs returned without rejection or transport errors. Question-directed reanalysis considers alternative finite predicate boundaries in source sentences; polar role binding retains argument/direction constraints, rejects ambiguous subjects and distinguishes interrogative source text from assertions. All existing tests retained. The small subgroup gain does not establish broad reading competence. No dataset answers embedded, no checker modifications, no decision-core change. R01–R13 OPEN; BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-query-role-reanalysis/aggregate.json).


## Follow-up — lexical meaning and typed adjunct extraction (2026-12-24 JST)

Adopted implementation [`ea3f1a2d0ebcd03907dc6b73a8308e03c9ece1bc`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ea3f1a2d0ebcd03907dc6b73a8308e03c9ece1bc). Expands nominal concept alignment and name fragments, directed lexical verb entailment, and semantic/morphological matching for typed adjuncts while preserving nominal phrase boundaries and directional location roles. Native Linux/Windows/sanitizer [CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51431784085), actual [WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51431783976), and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51431848842) passed; 1,996 native dialogue turns passed.

| Benchmark | Previous | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.6 / 2.5% | 1.6 / 2.5% | 98.4373 / 99.5703% |
| Multi-IF pooled | 17.2610% | 17.2610% | 100% |
| COLLIE | 2080/2080 | 2080/2080 | 100% |

CoQA internal closure increased 345 to 349; children's stories EM 3.5 to 3.6 and mid-high school F1 2.2 to 2.3. All previously measured aggregate groups retained or improved. Overall CoQA remains unchanged and far below the target. Product scope remains incomplete; further meaning extraction and instruction composition are required. No checker, dataset, answer references, legacy implementations, or decision core changed.

[Aggregate evidence](evidence/oracle-observation-20261224-lexical-roles/aggregate.json).


## Follow-up — discourse reference, auxiliary and relative roles (2026-12-24 JST)

Adopted implementation [`838192c28820f95f7bc4fed5826e936f9ea3d666`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/838192c28820f95f7bc4fed5826e936f9ea3d666). Adds nominal possessive/of relationships, compatible human antecedents, aspect-aware passive/progressive/perfect role binding, relative defining questions, and terminal name references in prior questions. Corrects destination-as-person extraction. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51433742613), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51433742706) and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51433803369) all passed; 2,009 dialogue turns and direct assertions passed.

| Benchmark | Previous | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.6 / 2.5% | 1.6 / 2.5% | 98.4373 / 99.5703% |
| Multi-IF pooled | 17.2610% | 17.2610% | 100% |
| COLLIE | 2080/2080 | 2080/2080 | 100% |

Children's stories F1 increased 4.8 to 4.9; all other reported group scores preserved. Internal closure decreased 349 to 348, an internal resolution diagnostic rather than official correctness. The overall CoQA score is unchanged; full natural-language understanding and Multi-IF constraint composition remain incomplete. No checker, dataset, answer references, legacy implementations or decision core changed.

[Aggregate evidence](evidence/oracle-observation-20261224-discourse-auxiliary-relative/aggregate.json).

## Follow-up — source semantic coordinates and discourse continuity (2026-12-24 JST)

Adopted implementation [`1a3dca5324b0e85a56367fc9d5ee97651d114740`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1a3dca5324b0e85a56367fc9d5ee97651d114740), based on main `0ca56c26099b8c9e9e8f9c6a65bb59affb564175`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51435606452), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51435606627), and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51435673779) all passed. Native dialogue regression: 2,026 turns. No decision-core, benchmark checker, dataset, legacy implementation, or answer reference changed.

| Benchmark | Previous main | Adopted revision | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.6 / 2.5% | **1.9 / 2.9%** | 98.4373 / 99.5703% |
| Multi-IF pooled | 17.2610% | 17.2610% | 100% |
| COLLIE | 2080/2080 | **2080/2080 (100%)** | 100% |

| CoQA group | Previous EM / F1 | Current EM / F1 |
|---|---:|---:|
| Children stories | 3.6 / 4.9 | 4.0 / 5.4 |
| Literature | 0.9 / 1.5 | 1.2 / 1.9 |
| Mid-high school | 1.4 / 2.3 | 1.6 / 2.6 |
| News | 0.8 / 1.5 | 1.0 / 1.8 |
| Wikipedia | 1.7 / 2.7 | 2.0 / 3.1 |

All official aggregate groups retained or improved (floating-point rounding tolerance 1e-12 for pooled metrics). All 23,510 ordinary API inputs returned without rejection or transport error and without web calls in the fixed benchmark run. CoQA internal closure 348 to 398 out of 7983, a resolution diagnostic rather than correctness. Added question-local partial proposition frames; independent nominal/quantity/choice coordinates; subject, predicate, object and adjunct alignment; source-local anaphoric chains; retention of explicit question participants independent of answer success; nominal genitive/of/apposition and stranded preposition interpretation. Ambiguous competing evidence remains subject to the unchanged HDS decision path.

Earlier integration candidate `6dc21f834a5a3aefcae4cfad5b183c609744f12e` failed AddressSanitizer on absent relation-marker index arithmetic and was not adopted. The corrected revision passed leak-enabled CI and independent scoring. CoQA aggregate remains near the bottom of the scale: only 152/2381 WHAT and 7/638 DID questions reached internal resolution; full meaning extraction, discourse and instruction composition remain incomplete. R01–R13 OPEN; BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-semantic-extraction/aggregate.json).


## Follow-up — integrated semantic extraction and multilingual JSON contracts (2026-12-24 JST)

Adopted implementation [`189e553490cb0a70f1f57a608475c56be0ff8851`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/189e553490cb0a70f1f57a608475c56be0ff8851), merging independently verified semantic-extraction main `471bdc880695bdd3aa2241a5edd149c2683d1c0a` and multilingual contract candidate `e0bf7533a62fa0eefdbfa4ffd55ecd894f60ec11`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51436923885), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51436923907), [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51436962966) all passed; 2,032 native dialogue turns.

| Official benchmark | Previous main | Integrated | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.9 / 2.9% | 1.9 / 2.9% | 98.4373 / 99.5703% |
| Multi-IF pooled average | 17.2610% | **17.7034%** | 100% |
| COLLIE | 2,080 / 2,080 | 2,080 / 2,080 | 100% |

All official aggregate group metrics retained or increased; all 23,510 inputs were returned through the ordinary API. JSON format strict passes increased from 0 to 217 of 829 instructions by explicit multilingual response-format intent, serializing unresolved status without promoting it to accepted content. Source-local nominal composition, bounded quantity and ownership relations remain connected to the existing HDS decision core. CoQA internal closure changed from 398 to 397 (not a correctness metric); official EM/F1 were unchanged in every domain. No dataset, answer key, scorer, decision core, or frozen implementation changed. CoQA and Multi-IF remain substantially below target; R01–R13 OPEN, BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-integrated-semantic-json/aggregate.json).


## Follow-up — local polar and measurement coordinates with persistent format controls (2026-12-24 JST)

Adopted implementation [`8f812284d01f2dcd1484fa13f9acfd523ffb5cc7`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8f812284d01f2dcd1484fa13f9acfd523ffb5cc7), based on `3965ab3a7f7d2f4cbb84b4fb8be2957b5e4ddc0f`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440760609), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440760552), [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440882884) all passed; 2,052 native dialogue turns.

| Official benchmark | Previous main | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.9 / 2.9% | 1.9 / 2.9% | 98.4373 / 99.5703% |
| Multi-IF pooled average | 17.7034% | **17.8196%** | 100% |
| COLLIE | 2,080 / 2,080 | 2,080 / 2,080 | 100% |

CoQA children-stories F1 5.4% → 5.5% with all other official group metrics retained; internal closure 397 → 401 (not correctness). Source-local measurement coordinates, independently asserted matrices, grammatical polar entailment and adopted human-answer referents add general capabilities. Output controls preserve deictic format ownership and use explicit interval notation in diagnostics without inserting a comma. The earlier measurement candidate `5181c748b43ed624092740d290e3deb24b9cb48b` was not adopted: its live HTTPS job failed on an invalid HTTP 200 search response; the integrated successor passed live WebRun without any web-code modification. All 23,510 ordinary API inputs returned. No benchmark items or answers embedded, no checker modification, no decision-core or frozen implementation change. Targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-polar-matrix-coordinates/aggregate.json).


## Follow-up — nominal identity, causal edges and multilingual composition (2026-12-24 JST)

Adopted implementation [`8665d1eb0f5f83c2c3ce469e1653a7dc47096065`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8665d1eb0f5f83c2c3ce469e1653a7dc47096065), based on `37e1c65eb9d87ba912a24bd9f8e8da205ff09d02`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51443908985), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51443908987), [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51443789438) all passed; 2,061 native dialogue turns.

| Official benchmark | Previous main | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.9 / 2.9% | **2.0 / 3.0%** | 98.4373 / 99.5703% |
| Multi-IF pooled average | 17.8196% | **18.2690%** | 100% |
| COLLIE | 2,080 / 2,080 | 2,080 / 2,080 | 100% |

All official aggregate group metrics retained or increased. Source-local embedded nominal identity and acronym expansion, explicit causal coordinates and multilingual quote, prefix/suffix and cardinality composition feed existing evidence and output constraints. CoQA internal closure 401 → 412 (not correctness); causal extraction did not independently raise aggregate CoQA scores. The intermediate candidates were not adopted; one actual WebRun job each failed on external responses, while the integrated candidate passed all actual WebRun jobs. All 23,510 ordinary API inputs returned. No benchmark-specific answers, checker changes, decision-core changes or frozen implementation changes. Targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-causal-identity-cardinality/aggregate.json).


## Follow-up — dictionary morphology and role binding (2026-12-24 JST)

Implementation: [`f2ac7db`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f2ac7db65e815d5a4e138f0ab3d6688cd4401825). Dictionary-attested productive verb morphology including silent-e and -ie inflection; nominal property, owner and cardinality coordination; explicit existential and possession semantics; modal/report/intent boundary preservation; negation and parallel subject follow-up. Decision core and frozen implementations unchanged. Native 2,081 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51446825899), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51446825934), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51446835458) all passed. Official CoQA EM 2.1%, F1 3.1% (7,983 turns); Multi-IF overall 18.26901089168997% (13,447 turns); COLLIE 2,080/2,080. No aggregate group regression compared with previous main. CoQA and Multi-IF remain substantially below target. Evidence: [aggregate.json](evidence/oracle-observation-20261224-dictionary-morphology-presence/aggregate.json).


## Follow-up — output ownership and paragraph coordinates (2026-12-24 JST)

Implementation: [`e5a0388`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e5a0388f9eecac6a4d4af3027659b785d9491ba1). Complete response-owned formatting directives now bind independently of an unfamiliar content-request verb; alternate first-word-of-paragraph formulations share the same ordinal constraint. Native 2,081 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51449327007), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51449326979), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51449335113) all passed. CoQA EM 2.1%, F1 3.1%; Multi-IF overall 18.26901089168997% → 18.281483607623866%; COLLIE 2,080/2,080. All prior main aggregate group metrics retained or improved. The preceding matrix-extraction variants with CoQA regression were not adopted. The decision core, official checkers and frozen versions are unchanged. Targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-output-ownership-paragraph-start/aggregate.json).


## Follow-up — matrix assertions and grouped numerals (2026-12-24 JST)

Implementation: [`1151411`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1151411afd90d93d12e13783f178b634203e217c). Source matrix extraction retains an explicitly causal, temporal or concessive adjunct without promoting its unestablished event. English grouped integers are preserved as a single quantity across the reading graph and span grammar; approximate and bounded quantities retain their explicit qualifier. Native 2,087 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51450853355), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51450853437), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51450863284) all passed. CoQA EM 2.1%, F1 3.1% overall (Wikipedia EM 2.4 → 2.5%, F1 3.5 → 3.6%); Multi-IF 18.281483607623866%; COLLIE 2,080/2,080. All prior aggregate groups retained or increased. The localized title-only candidate was not adopted because later-turn Multi-IF metrics regressed. The decision core, official checkers and frozen versions are unchanged. Targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-matrix-grouped-numerals/aggregate.json).


## Follow-up — controlled participles and voice (2026-12-24 JST)

Implementation: [`997705e`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/997705e0a2343d888d6b8924f3c9c4631cb084f1). Independently asserted reduced participial and actual-perception clauses retain their grammatical controller; intention and report scope remain separate. Simple active interrogatives can retrieve source roles from an explicit passive agent, and the span parser cannot treat a passive patient plus auxiliary as an agent. Native 2,097 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51453165145), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51453165078), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51453174205) all passed. CoQA EM 2.1%, F1 3.1%; Multi-IF 18.281483607623866%; COLLIE 2,080/2,080. All measured prior main score groups retained; no score gain in this candidate. Internal CoQA closure decreased from 417 to 413. Independent aggregate diagnostic: 500 documents, 4,405 source frames, 6,937 reading turns with no evidence and no ambiguity/conflict block. Decision core, official checkers and frozen versions unchanged. Targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-controlled-predication-voice/aggregate.json).


## Follow-up — controlled decision and predicative relatives (2026-12-24 JST)

Implementation: [`4bf4178`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4bf4178e71d3659b45030723d24ed1e476ce347e). Matrix action extraction preserves infinitival decision/intent operands including intervening adjuncts, without asserting the intended event. Copular class descriptions with relatives project the explicit relative predicate onto the grammatical subject. Native 2,103 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51454178069), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51454178062), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51454186399) all passed. CoQA overall EM 2.1%, F1 3.1%; children stories EM 4.1 → 4.2%, F1 5.6 → 5.7%; Multi-IF 18.281483607623866%; COLLIE 2,080/2,080. No prior aggregate score group regressed. Decision core, official checkers and frozen versions unchanged. CoQA and Multi-IF targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-controlled-decision-relatives/aggregate.json).


## Follow-up — grammatical coordination and creative retry (2026-12-24 JST)

Implementation: [`975fff2`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/975fff244e1dcbbec0025b051bbb02af13e3812a). Coordinated clauses inherit the grammatical subject from passive or active statements rather than the prior semantic agent; the legacy event index obeys the same scope. A failed but understood creative task retains its typed plan and constraints for explicit correction, without promoting a diagnostic to adopted content. Paragraph-initial literal realization separates the requested word from punctuation. Native 2,116 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51456577689), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51456577658), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51456586652) passed. CoQA overall EM 2.1%, F1 3.1%; children stories EM 4.2 → 4.3%, F1 5.7% retained; Multi-IF 18.281483607623866%; COLLIE 2,080/2,080. No prior aggregate group regressed. No Multi-IF score gain. Decision core, official checkers and frozen versions unchanged. Targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-coordination-creative-retry/aggregate.json).


## Follow-up — compositional multilingual quantity grammar (2026-12-24 JST)

Implementation: [`f76491b`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f76491ba96868de7ff2b654d6a72fc54bc34f6dd). Seven non-English locales independently bind response ownership, modality, operation, quantity and unit, including localized number words; Hindi sentence boundaries and additive continuation ownership are preserved. Only complete output-control parses are accepted. Native 2,118 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51458072855), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51458072869) and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51458081276) all passed. Multi-IF 18.281483607623866 → 18.439443419776246%; CoQA EM 2.1%, F1 3.1%; COLLIE 2,080/2,080. No prior aggregate score group regressed. Decision core, official checkers and frozen versions unchanged. CoQA and Multi-IF targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-localized-quantity-grammar/aggregate.json).



## Follow-up — document topic and compatible output conditions (2026-12-24 JST)

Implementation: [`18df5ba`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/18df5ba418a5e40414a985fa6656e7032f7cf9a3). Explicit document-wide topic questions retrieve existing source-extractive summaries; narrative focus uses distinct asserted actor events with ambiguity checks. Incomplete content requests retain their unresolved state while independently compatible output predicates are realized using the unchanged internal contract verifier. Native 2,122 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51465140354), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51465140372), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51465149480). CoQA overall official EM 2.1%, F1 3.1% (unrounded F1 3.1268765583216704 → 3.1306291817911243%; children stories F1 5.7 → 5.8%); Multi-IF pooled average 18.439443419776246 → 18.547861995199995%; COLLIE 2,080/2,080. The localized surface grammar candidate with Multi-IF regression was not adopted. The decision core, official checkers and frozen implementations remain unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-document-topic-status/aggregate.json).


## Follow-up — shared nominal source evidence (2026-12-24 JST)

Implementation: [`ec79e57`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ec79e57df14ada4845d4cd80eb10f0eb2e7b018c). Source-extractive nominal relation decoding shares explicit owner/relation/value coordinates across supplied documents and retrieval. Exact source title prefixes and short conventional citation annotations are normalized without replacing evidence; coordinated property labels share their explicit owner. Non-subsective modifiers are not silently dropped. Native 2,124 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51467074505), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51467074563) (failed Windows live provider on first attempt; failed-job retry passed), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51467082338) passed. The prior main post-adoption WebRun failed and its failed-job retry also failed ([run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51465774133)). CoQA official EM 2.1%, F1 3.1% (unrounded F1 3.1306291817911243%); Multi-IF 18.547861995199995%; COLLIE 2,080/2,080. No aggregate score group regressed and CoQA individual score decreases = 0 in local fixed oracle. No score increase in this repair. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-shared-nominal-evidence/aggregate.json).


## Follow-up — localized comma control (2026-12-24 JST)

Implementation: [`fbdcb41`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/fbdcb4168a8e3431f1476afefaa2d9f4e25658b1). Complete localized prohibitions separate response owner, operator and comma noun into a common punctuation predicate. Native 2,124 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51468530743), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51468530772) (Windows live-source check failed once; failed-job retry passed), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51468539326) passed. Multi-IF pooled average 18.547861995199995 → 18.552539263675204%; CoQA EM 2.1%, F1 3.1%; COLLIE 2,080/2,080. No prior aggregate score group regressed. The distinct-answer candidate and source-question routing candidate did not improve the measured scores; the localized keyword candidate regressed and was not adopted. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-localized-comma-control/aggregate.json).


## Follow-up — multilingual clause boundaries (2026-12-24 JST)

Implementation: [`43e3835`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/43e383514a20778e4e00c23e9b568fb7635b57f4). Retained content clauses preserve orthographic word boundaries in spaced scripts independently of reply language and Japanese canonical meaning coordinates. Native 2,126 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51470103884), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51470103882), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51470111953) all passed. Multi-IF pooled average 18.552539263675204 → 18.564353073861977%; CoQA EM 2.1%, F1 3.1%; COLLIE 2,080/2,080. No prior aggregate score group regressed. The auxiliary-subject extraction candidate with an individual CoQA F1 decrease was not adopted. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-multilingual-clause-boundaries/aggregate.json).


## Follow-up — temporal reading scope (2026-12-24 JST)

Implementation: [`748ee40`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/748ee40353c8a444a1fb16816f039deab501fa64). Equivalent fronted temporal interrogatives normalize to shared question roles; explicit question heads and standalone WH fragments retain source-reading scope. Independent coordinated asserted matrices remain distinct even without a comma. Native 2,132 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51473132546), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51473132552), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51473140608) all passed. CoQA official EM 2.1%, F1 3.1% (unrounded EM 2.1107353125391457 → 2.12326193160466%; F1 3.1306291817911247 → 3.143155800856639%); one individual turn improved and none regressed. Multi-IF 18.564353073861977% unchanged; COLLIE 2,080/2,080. No aggregate score group regressed. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-temporal-reading-scope/aggregate.json).


## Follow-up — multilingual layout coordination (2026-12-24 JST)

Implementation: [`8e19293`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8e19293c56b4ab2ee63eb13751343c63b9f0ad8f). Complete localized output controls bind paragraph count, emphasis cardinality, paragraph-initial literal and divider predicates; conjunctions retain separate output conditions. Original literal capitalization and source ownership are preserved. Native 2,133 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51474526994), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51474526982), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51474540368) all passed. Multi-IF pooled average 18.564353073861977 → 18.591698995715408%; CoQA EM 2.1%, F1 3.1% (identical individual predictions); COLLIE 2,080/2,080. No aggregate score group regressed. A separate localized lexical grammar candidate regressed and was not adopted. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-multilingual-layout-coordination/aggregate.json).

## Follow-up — abbreviation context binding (2026-12-24 JST)

Implementation: [`23cdf14`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/23cdf14b039317cd7d1a428dfca1942b7f8a145a). Independent reanalysis of abbreviations and initials preserves the original reading path and maps the recovered evidence to the original source. Answer adoption is independent from adoption of a canonical participant/event binding: an alternative parse without a canonical binding does not silently replace the retained reference coordinates. The next complete question is verified from the source. Native 2,144 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51479524306), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51479535449), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51479531164) all passed. A separate same-commit Windows live retrieval attempt failed because its required source was unavailable; the complete independent WebRun run passed without code or test changes. CoQA official EM 2.1%, F1 3.2% (unrounded EM 2.12326193160466 → 2.1483151697356884%; F1 3.143155800856639 → 3.16940205032724%); three individual turns improved and none regressed. Multi-IF 18.591698995715408% unchanged; COLLIE 2,080/2,080. No aggregate score group regressed. Direct source-boundary changes and the initial alternate-parse candidate were not adopted because they reduced prior scores. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-abbreviation-context-binding/aggregate.json).


## Follow-up — observation closure and multilingual continuation (2026-12-24 JST)

Implementation: [`1f67ebd`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1f67ebd80274c4f1a57fc5e523895e870f327539). Observation of a semantic path alone does not suppress independently verified source relations: evidence, contradiction or a real scope/identity block must be present. Independent attributed quotations are separated from asserted world facts; localized explicit same-format/requirements wrappers bind to the same accepted-answer contract. Native 2,152 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51482267908), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51482268032), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51482294477) all passed. CoQA official EM 2.2%, F1 3.2% (unrounded EM 2.1483151697356884 → 2.1608417888012026%; F1 3.16940205032724 → 3.181928669392754%); one individual turn improved and none regressed. Multi-IF 18.591698995715408% unchanged; COLLIE 2,080/2,080. All 23,510 ordinary API turns returned and no aggregate score group regressed. The isolated attribution and continuation changes did not independently increase scores. Aggregate-only Multi-IF diagnostic exposes particularly low strict completion of suffix, quotation, paragraph and bullet predicates. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-observation-closure-continuation/aggregate.json).


## Follow-up — status presentation and localized contract integration (2026-12-24 JST)

Implementation [24ddf48](https://github.com/gatchimuchio/MINIDORA-BETA/commit/24ddf487db0f9ce7b310014875719b5a571eff17) integrates the quantity module with explicit unresolved-status presentation ownership, localized compositional count grammar, and source-grounded age-at-event and naming/reference providers. The English continuation grammar is retained unchanged because expanding it in this candidate caused a closure regression. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,183 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51486625220), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51486625106), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51486661170) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.1608417888012026%, 3.181928669392754%; identical predictions); Multi-IF pooled 18.591698995715408% → **20.763621673410043%**; COLLIE **100%** (2,080/2,080). The Multi-IF improvement is output-control compliance, not improved semantic closure (1,089 unchanged). The new reading providers pass independent synthetic capability tests but do not raise CoQA. All 23,510 turns returned and no aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-status-and-localized-contract-integration/aggregate.json).


## Follow-up — reversible typography, factive clauses and status composition (2026-12-24 JST)

Implementation [0c46bf8](https://github.com/gatchimuchio/MINIDORA-BETA/commit/0c46bf8b32c8e9ca50c49696ce468941bf165572) adds reversible typography projection, independent finite factive-clause extraction with preserved original evidence, and status paraphrase selection that never discards an already satisfied output predicate. These providers are verified on independent native capability tests. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,192 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489463150), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489463120), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489518850) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.1608417888012026%, 3.181928669392754%; identical predictions); Multi-IF pooled **20.763621673410043%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned, and all aggregate score groups are unchanged. No benchmark gain is claimed. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. A localized lexical-predicate candidate regressed Multi-IF and was excluded. A separate pre-existing misclassification of an embedded belief as an asserted fact was exposed; two broad scope-correction candidates passed native tests but decreased CoQA and were not adopted. A role-preserving correction remains open. [Aggregate evidence](evidence/oracle-observation-20261224-factive-status-typography/aggregate.json).


## Follow-up — source-grounded scalar polar comparison (2026-12-24 JST)

Implementation [1d10a04](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1d10a041cecee94748e05ec8430f9010ad004206) adds source-grounded scalar polar comparison with exact units, bounded numeric precision, independent ambiguity rejection, and lexical verb entailment for role alignment. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,199 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51490815891), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51490815947), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51490841227) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.1608417888012026% → 2.173368407866717%, 3.181928669392754% → 3.1944552884582684%; one improved turn, zero regressed); Multi-IF pooled **20.763621673410043%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned. No aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-scalar-polar/aggregate.json).


## Follow-up — temporal roles, discourse chains and multilingual output controls (2026-12-24 JST)

Implementation [a48c88f](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a48c88fd46783726cc5578fa2c8d15dbbedb82c5) adds explicit temporal event-role projection, count-question ellipsis, source-local nominal and pronominal chains including nonhuman/plural subjects and negation, and multilingual literal placement, numbered sections, title wrappers, layout illustrations and verbatim request reproduction. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,218 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495625890), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495625846), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495635944) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.173368407866717%, 3.1944552884582684%; identical predictions); Multi-IF pooled **20.763621673410043% → 21.061849974060003%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned. No aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-multilingual-format/aggregate.json).


## Follow-up — causal, manner, feeling and ownership relations (2026-12-24 JST)

Implementation [00b00a6](https://github.com/gatchimuchio/MINIDORA-BETA/commit/00b00a6fddbfcf86f8a9f0eef0719f03730f762c) adds source-grounded causal pronoun projection, manner adverbs, feeling states, ownership and empty/nonempty container relations. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,230 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51496431340), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51496431313), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51496442189) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.173368407866717% → 2.185895026932231%, 3.1944552884582684% → 3.206981907523783%; one improved turn, zero regressed); Multi-IF pooled **21.061849974060003%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned. No aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-causal-state-ownership/aggregate.json).


## Follow-up — shared subjects, transfer frames and localized artifact cardinality (2026-12-24 JST)

Implementation [5406c72](https://github.com/gatchimuchio/MINIDORA-BETA/commit/5406c72a4ea363bd0db58302d7ddc4b82ddde692) compiles asserted shared-subject and appositive clauses, recipient-passive and active transfer frames, nominalized duration relations, and localized document cardinality and coordinated response controls. C177 was excluded after a Multi-IF regression. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,241 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51498629830), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51498629944), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51498637470) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.185895026932231%, 3.206981907523783%; identical predictions); Multi-IF pooled **21.061849974060003% → 21.249076714553798%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned. No aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-transfer-localized-artifact/aggregate.json).


## Follow-up — semantic grammar composition and response boundary preservation (2026-12-24 JST)

Implementation [f042a76](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f042a76d22dae3177afd7074dc31a52f6e69ed58) composes supplementary source-local quotation attribution, adverb and adjunct grammar, contractions, list arguments, completion events, adopted-object reference, subject-controlled temporal matrices, finite-boundary recovery, semantic and auxiliary roles with supplementary graphs, and explicit output assurance and paired ending controls. Markdown illustration bodies are separated from requested content; independently stated terminal boundary operators preserve literal punctuation. Supplemental frames are never transplanted as canonical cursor indices. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,258 dialogue turns and independent grammar assertions passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673822), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673854), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504718759) passed. CoQA official EM 2.2%, F1 3.2% (unrounded EM 2.185895026932231%, F1 **3.2153329869007923%**, previously 3.206981907523783%; 3 changed predictions, 1 improved and 0 regressed). Multi-IF pooled **21.266047276713447%**, previously 21.249076714553798%; all language/turn aggregate groups nondecreasing. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-paired-boundary/aggregate.json).


## Follow-up — multilingual compositional title controls (2026-12-24 JST)

Implementation [c0b69d6](https://github.com/gatchimuchio/MINIDORA-BETA/commit/c0b69d6cd440a721787295f028eda73bf1b0d3d0) composes multilingual title and heading controls through independently recognized response ownership, operation, requested role, delimiter, and explicitly introduced illustration. The source text and requested title format remain distinct; the HDS decision core, official checkers, and frozen implementations remain unchanged.

Native 2,258 dialogue turns and independent grammar assertions passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51506135440), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51506135436), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51506189055) passed. CoQA official EM 2.2%, F1 3.2% (unrounded EM 2.185895026932231%, F1 **3.2153329869007923%**, unchanged predictions on 7,983 turns). Multi-IF pooled **21.317441519187376%**, previously 21.266047276713447%; all language/turn aggregate groups nondecreasing. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-flex-title/aggregate.json).


## Follow-up — auxiliary role and copular gap composition (2026-12-24 JST)

Implementation [8c3f83f](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8c3f83ff6e1c788bac3b18aca89f8365c8497c91) extends source-grounded auxiliary inversion and copular subject-gap questions by composing exact tense, aspect, voice, identity, and explicit source participant/operand roles. The HDS decision core, independent official checkers, and frozen implementations remain unchanged.

Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51507322013), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51507322093), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51507369297) passed. CoQA official EM 2.2%, F1 3.2% (mid-high school domain F1 2.8% → 2.9%; internal closure 432 → 434). The [exact remote C202 comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51509703402) confirmed unrounded EM 2.1984216459977453%, F1 3.237933095464824%, three improved predictions and zero regressed against C197. Multi-IF pooled **21.317441519187376%** unchanged; all language/turn and instruction-ID aggregate groups unchanged. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-auxiliary-gap/aggregate.json).

## C208 — grounded disjunctive question inference (2026-12-24 JST)

Implementation [96156c3](https://github.com/gatchimuchio/MINIDORA-BETA/commit/96156c3b2c72fd126ccc3bc9d53d37f721f09990) adds source-grounded disjunctive questions by binding explicit alternatives to one shared subject, predicate, tense and semantic role. It does not infer a missing alternative from the absence of evidence. The HDS decision core, independent official checkers, and frozen implementations remain unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51510006525), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51510006537), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51510063311) passed.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51510006537/artifacts/17737756767) (GitHub sign-in may be required).
- [Aggregate evidence](evidence/oracle-observation-20261224-disjunctive-role/aggregate.json): CoQA official EM 2.2%, F1 3.3%; [exact comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51511021470) EM 2.1984216459977453% → 2.2109482650632595%, F1 3.237933095464824% → 3.250459714530338%, one improved prediction, zero regressed across 7,983 turns. Multi-IF pooled **21.317441519187376%** unchanged, including every aggregate language/turn and instruction-ID group. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.

## C213 — quantity, identity, attribute and causal meaning (2026-12-24 JST)

Implementation [9f28e65](https://github.com/gatchimuchio/MINIDORA-BETA/commit/9f28e65bd89a06884f4500a4075e9c6cdeceaae2) extends quantified subject gaps, source-described identification, scalar color/shape attributes, nominal modifiers, and inversion over explicit causal relations. Existing contextual handling is preserved when multiple causes share a predicate. HDS decision core, official checkers and frozen implementations are unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51512386387) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51512386382) passed; [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51511910522) measured the identical C211 runtime (C213 only corrects the new test expectations to preserve original number spelling).
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51512386382/artifacts/17738641160) (GitHub sign-in may be required).
- [Aggregate evidence](evidence/oracle-observation-20261224-attribute-cause/aggregate.json): CoQA official EM 2.2%, F1 3.3%; [exact C213 comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51512866995) EM 2.2109482650632595% unchanged, F1 3.250459714530338% → 3.2540387485490565%, one improved and zero regressed across 7,983 turns. Multi-IF pooled **21.317441519187376%** unchanged, including every aggregate language/turn and instruction-ID group. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.

## C218 — relative roles, scalar properties and spatial relations (2026-12-24 JST)

Implementation [86be203](https://github.com/gatchimuchio/MINIDORA-BETA/commit/86be2036d7e341ddee4e9c04f8926135fceb723a) extends relative-clause attachment to place, destination, origin and instrument roles; exact scalar attributes preserve the measured dimension and unit; spatial answers retain stated relations such as “near” rather than returning only a landmark. The HDS decision core, official checkers and frozen implementations are unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51514931478) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51514931444) passed; [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51515188045) measured this exact product revision.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51514931444/artifacts/17739650746) (GitHub sign-in may be required).
- [Aggregate evidence](evidence/oracle-observation-20261224-relative-scalar-spatial/aggregate.json): CoQA official EM 2.2%, F1 3.3%; [exact C218 comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51516588406) EM 2.2109482650632595% → 2.2234748841287737%, F1 3.2540387485490565% → 3.2665653676145707%, one improved and zero regressed across 7,983 turns. Multi-IF pooled **21.317441519187376%** unchanged across every aggregate language/turn and instruction-ID group. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.


## C225 — scalar comparisons and grounded role continuity (2026-12-24 JST)

Implementation [4e0b2fc](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4e0b2fcf4d9a80d967c81c0d3c5a82ae2a117ed5) extends explicit same-dimension scalar comparisons and source-grounded proposition binding for role-only conversational continuations, preserving terminal source delimiters. The HDS decision core, official checkers and frozen implementations are unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51518139910) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51518139904) passed; [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51518509977) measured this exact product revision.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51518139904/artifacts/17740223750) (GitHub sign-in may be required).
- [Aggregate evidence](evidence/oracle-observation-20261224-comparison-role-continuity/aggregate.json): CoQA official EM 2.2%, F1 3.3%; [exact C225 comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51519491051) EM 2.2234748841287737% → 2.236001503194288%, F1 3.2665653676145707% → 3.279091986680085%, one improved and zero regressed across 7,983 turns. Multi-IF pooled **21.317441519187376%** unchanged across every aggregate language/turn and instruction-ID group. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.


## 2026-12-25 — reusable source reading providers

[Implementation 72562ab](https://github.com/gatchimuchio/MINIDORA-BETA/commit/72562ab3f39708b1e2d66ccb5a4bd3c149c4506f) connects four independent providers via the existing decision boundary: typed span retrieval, conversational expansion, grounded proposition/inference, and provider reconciliation. These directly implement contextual reading, basic semantic manipulation and inference capabilities. Native regression and unchanged official measurements are documented in [BENCHMARKS.md](BENCHMARKS.md#follow-up--modular-retrieval-context-and-reasoning-2026-12-25-jst). Retain the old accepted-answer path and continue adding providers; BETA_COMPLETE=false.


## Follow-up — document overview, temporal semantics and quotation (2026-12-26 JST)

Implementation [9895447](https://github.com/gatchimuchio/MINIDORA-BETA/commit/989544765975266ac3b49ca85246db3d69a438b6) adds four independent grounded reading providers and extends reconciliation without modifying the decision core or the official checkers. Native [CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612696), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612699) and [exact official comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612730) passed; all 23,510 inputs returned with no API rejection, transport error or WebRun call in the oracle. The Windows live WebRun provider returned HTTP 403 on the first attempt, and the individually retried job passed. Native 2,279 existing dialogue turns and 82 new independent checks passed. CoQA 7,983 turns: EM 3.604534636101716% → 3.804960541149944%; F1 5.2573601275750566% → 5.503191298575339%. 41 changed predictions, 24 improved, one decreased among previously unresolved turns, zero previously resolved answer texts changed. Each of the five populated source domains improved both rounded metrics. Multi-IF pooled 21.317441519187376% and all aggregate/instruction-ID groups unchanged; COLLIE 2,080/2,080 unchanged. [Aggregate record](evidence/oracle-observation-20261226-reading-expansion/aggregate.json). Unrestricted reading comprehension is not established; construction remains active.


## Follow-up — spatial relations and source identity (2026-12-26 JST)

Implementation [6984be0](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6984be068a9fd5aa10fb154902a2de4f0182c6d1) expands source identity, location/containment/direction, explicit alias and strict sense-based proposition proof, and numeric equality. The exact source revision passed [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745550), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745488), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745507). 2,279 existing dialogue turns and 190 cumulative independent module checks passed locally. CoQA EM 3.804960541149944% → 3.8550670174120008%; F1 5.503191298575339% → 5.553297774837396%; eight changed predictions, four improved, zero decreased, zero previously resolved changes. Multi-IF 21.317441519187376% and COLLIE 2,080/2,080 unchanged across aggregate groups. All 23,510 turns returned. [Aggregate evidence](evidence/oracle-observation-20261226-relational-reading/aggregate.json). The small increase does not establish broad comprehension; modular expansion continues. The main tree integrates these verified source blobs with the previously published documentation.


## Follow-up — broad meaning extraction, propositions and discourse (2026-12-26 JST)

Implementation [8701039](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8701039a4a8f57f74deac59bceee67ef31dc035d) adds seven cooperating, C17-only grounded reading modules (3,195 source lines): broad extraction, semantic proposition and polarity verification, discourse reconstruction, query projection, explicit causal/purpose/method extraction, source-clause projection, and evidence coordination. They run after established answer routes and retain the existing HDS decision core, frozen implementations, datasets and official scorers. New eligibility follows independent source evidence rather than replacing a hard conflict or treating an incomplete prior answer as a fact. Existing native tests and 250 new independent/integration checks passed locally.

The exact revision passed [Linux/Windows/sanitizer CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51866613801), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51866613827) and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51866613783). CoQA 7,983 turns: EM **3.8550670174120008% → 6.567080045095828%**, F1 **5.553297774837396% → 9.178486390124432%**; 653 changed predictions, 360 improved, two decreased among previously unresolved turns, zero previously resolved answer changes, and internal closure **825 → 1,478**. All five populated source domains improved both rounded metrics. Multi-IF pooled **21.317441519187376%** and all aggregate groups unchanged. COLLIE **100%** (2,080/2,080), all groups unchanged. All 23,510 turns returned without transport errors or rejection. [Aggregate evidence](evidence/oracle-observation-20261226-wide-reading/aggregate.json). The two diagnostic score decreases are retained in the record: they are not hidden or treated as established-answer changes. BETA_COMPLETE=false; further capability development continues.


## Follow-up — temporal chains, alternatives and condition composition (2026-12-26 JST)

Implementation [a60d360](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a60d3603534b747594917182504a8c2b04440415) adds three independent grounded providers (1,017 C17 source lines) for event-chain and explicit sequence/transitive inference; independent alternative/comparative propositions; and multi-condition intersection, shared attributes and differences with combined original evidence. Their independent fixtures passed 20, 28 and 27 checks, respectively. Existing HDS decision core, frozen implementations and official checkers remain unchanged.

The exact revision passed [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51867332689), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51867332771), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51867332696). CoQA EM **6.567080045095828%**, F1 **9.178486390124432%**, identical across all 7,983 predictions to 8701039; no changed, improved, or regressed turns, no existing resolved changes. Internal closure remains 1,478. Multi-IF pooled **21.317441519187376%** and all aggregate groups unchanged, COLLIE **100%** (2,080/2,080), all groups unchanged, and all 23,510 turns returned. [Aggregate evidence](evidence/oracle-observation-20261226-chain-reading/aggregate.json). The independently verified new operations did not raise CoQA on this fixed observation, so further development targets remaining gaps rather than claiming score improvement. BETA_COMPLETE=false.


## Follow-up — source reference alignment, entailment and nominal relations (2026-12-26 JST)

Implementation [30cd51d](https://github.com/gatchimuchio/MINIDORA-BETA/commit/30cd51d12cac551ebeed3ba79c56b8f03f1fc0ce) expands source-grounded participant alignment, semantic proposition inference, nominal relation extraction, and registry-based modular dispatch. All existing decision-core and official scorer files are unchanged. Native [CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286795), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286759), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286859) passed. CoQA EM **6.5921332832268575%**, F1 **9.214945444562481%** from 6.567080045095828% and 9.178486390124432%; 8 changed predictions, 3 improved, 0 regressed, 1 previously resolved answer text changed without official score decrease. Internal closure 1,478 → 1,485. Multi-IF 21.317441519187376% and COLLIE 100% (2,080/2,080) unchanged across aggregate groups. All 23,510 turns returned. [Aggregate evidence](evidence/oracle-observation-20261226-reference-entailment/aggregate.json). BETA_COMPLETE=false; further development continues.


## Measured development candidate — broad semantic expansion (2026-12-26 JST)

[ec76d4b](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ec76d4bcc5088771cc65d3274ae3860795fa9979) adds six independent semantic modules (1,674 source lines) for clause-wide retrieval, proposition and verb frames, discourse reformulation, reported content, and request-form projection. Existing 2,279 E2E turns and 192 new independent and public-entry fixtures passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149361), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149386), and [official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149362) passed. [Aggregate evidence](evidence/oracle-observation-20261226-broad-semantic/aggregate.json): CoQA EM **6.9617%**, F1 **9.7774%**, internal closure **1,640/7,983**, up from 6.5921%, 9.2149%, 1,485 respectively. All five populated domains improved; 71 turns improved, 22 decreased, and 16 previously resolved answer texts changed. The aggregate does not distinguish whether those 22 decreases include a previously resolved answer. The implementation is therefore retained as a development candidate while preservation is verified; it is not advertised as the current main build. Multi-IF **21.3174%** and COLLIE **100%** unchanged, all 23,510 inputs returned.


## Follow-up — protection valency and source identity (2026-12-28 JST)

The C17 protection provider adds `from` frames for `protect`, `shield`, `shelter`, `insulate`, and `safeguard` while retaining the existing `against` frames. The conflict guard compares normalized source tokens within each role, preserving determiners, singular and plural forms, and role boundaries. Question-to-source matching retains its semantic comparison. Compatible hazards retain their individual source evidence.

Local QC on base `baef8398644ef8ef67a4671d7e8308a44ffe446d` used VS 2022 x64 Release, `MD_WEB=OFF`, one build node, and two CTest jobs. The build exited `0`. All 38 original protection checks and 24 added source-identity checks passed. The selected CTest set passed 7/8 and exited `8`. The existing `chat` generator classification check failed with `0xc0000409` (expected `electrical equipment`, returned `machine`).

The independent baseline comparison supplied by supervision verified an exact archive of 1,007 tracked C-beta blobs and 531 build inputs at that base. The separate Windows VS 2022 x64 Release build exited 0 and the baseline chat test reproduced the same classification failure and CTest exit 8. Both existing Windows CI jobs for that base also show the same failure. The English `machine` classification and the test expectation remain unchanged. [Windows CI 52137102685](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52137102685/job/161217169497) · [Windows CI 52055318331](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52055318331/job/160955669012)

The 11 HDS decision-core files and the frozen C, Python, and Rust trees have no diff from the base. Official scoring was not run for this change. **BETA_COMPLETE=false**.

## Follow-up — typed composition, role coverage and pair references (2026-12-29 JST)

Base: `a1f7554320ce5a79fc06d25b9d1af97c04f32986`. Twelve independent C17 capacity providers plus a dispatch module add relative and part/whole quantities, corresponding participant/item pairs, exception sets, explicit positions and neighboring items, reciprocal relations, original-source and conversation pair references, and attachment/evaluation/compliance/journey frames. The latter four contribute 123 independently declared lexical frames / 246 tense-specific definitions. Explicit composition queries own their requested coordinate only when applicable; a missing or contradictory source proof does not authorize generic extraction. A positive original proof can also correct a legacy answer that combines two adjacent but distinct marked roles. All values remain subject to the existing HDS decision authority.

The previous English generator/motor classification contradicted the existing Japanese-canonical electrical-equipment fact. Two ordinary knowledge entries are aligned; the independent regression expectation is unchanged. No HDS decision-core, frozen implementation, benchmark dataset, oracle driver or official scorer is edited. Native evidence is recorded in [local.json](evidence/cbeta-growth-20261229/local.json); platform CI, live WebRun and fixed official oracle measurements for this source revision remain pending. BETA_COMPLETE=false.

## Follow-up — lexical participant coverage (2026-12-29 JST)

Based on `1bb07e2f1f384f08ac0789c494ece84ef96680be`, expand four existing valency domains (attachment, evaluation, institution and journey) with 50 independently declared lexical frames (100 tense-specific rules) and 62 additional independent/public-entry fixtures. The ordinary reading route and decision core are unchanged; the new rules extend the existing source-bound role projection. Fixtures include ambiguity, negation and non-entailment. Full native regression is not yet observed for this candidate; GitHub CI is the verification environment because the local runner cannot retrieve the complete checkout. BETA_COMPLETE=false.


### Source-role expansion — 2026-12-29 17:27 JST

Previous candidate `24eed7591a829e5285933b11dbf83a6a08947ce0` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52473050725) (Linux 425/425 independent valency cases, 43/43 ordinary entry, 2279 dialogue turns; Windows 161/161; sanitizer job successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52473050713) succeeded. New main fixed-oracle observation [52481904225](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52481904225) is pending. The completed prior oracle [52472718977](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52472718977) measured `a9a369e`: CoQA EM 7.121382938744833%, F1 10.045822372036904%, 104 improved and 23 decreased turns relative to `30cd51d`, including 11 previously resolved score decreases and 14 lost resolved statuses; Multi-IF overall 21.317441519187376%. These are not results of the newly promoted revision. Do not equate CI success with no benchmark regression.

This new candidate expands five already registered source-role providers (attachment, evaluation, institution, compliance, journey) with 33 lexical frames / 66 tense-specific definitions and 92 independently specified cases, including ordinary entry, polarity, uncertainty, conflict and non-entailment. The existing decision authority, frozen versions, benchmark data and scorers remain untouched. Native and live CI of this candidate are pending; direct local checkout is unavailable due to DNS. BETA_COMPLETE=false.


### Source-role expansion — 2026-12-29 18:26 JST

Previous candidate `a9e75764920a19a6fbe9a39376301fcd0db368bb` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52482366374) (Linux valency 517/517 including ordinary entry 51/51; all three jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52482366317) succeeded. The completed fixed-oracle run [52481904225](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52481904225) belongs to `24eed75`: CoQA EM 7.121382938744833%, F1 10.045822372036904%, 104 improved and 23 decreased relative to `30cd51d`, 11 previously resolved score decreases and 14 lost resolved statuses; Multi-IF overall 21.317441519187376%. These regressions remain open; no new score is claimed for `a9e7576` or the new candidate.

Extend five registered source-role providers with 30 lexical frames / 60 tense-specific definitions and 95 authored fixture cases (explicit source and recipient roles, origin/destination, negation, modality, contradiction and ordinary entry). The fixtures use independently specified invented participants and expected spans, with tense and question variants constructed from those scenarios. The existing decision authority, frozen versions, evaluation inputs and scorers are unchanged. Local Git checkout failed DNS; the verification branch activates existing native and live workflows. New CI results are pending. BETA_COMPLETE=false.


### Source-role expansion and negative surface parity — 2026-12-29 JST

Base `9092b97d693abae3caf6e42890a400c418fd159e` was promoted by a non-forced fast-forward after [native Linux/Windows/sanitizer CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52491549344) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52491549320) succeeded. Linux recorded 612/612 valency cases, including 61/61 ordinary entry, and 2,279 dialogue turns. The [completed fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52491109408) measures the preceding main `a9e7576`: CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF pooled mean 21.317441519187376%, COLLIE 2080/2080; 23 CoQA score decreases relative to the historical reference remain open. It is not a measurement of this candidate.

This candidate expands five registered source-role providers by 22 lexical frames (44 tense-specific definitions) and extends six shared negative-grammar definitions to cover role order and passive voice already represented by the positive grammar. It adds 105 independently authored scenario-based fixtures, including 10 ordinary-entry fixtures. The runtime decision core, frozen implementations, benchmark data and scorers are unchanged. The local runner cannot resolve github.com; native and live CI for the candidate are pending. No new measured scores or passing tests are claimed. BETA_COMPLETE=false.


### Source-role build repair and relation variants — 2026-12-29 JST

The current main remains `9092b97d693abae3caf6e42890a400c418fd159e`. Its [completed fixed-oracle run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52500565992) recorded CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080. CoQA 23 decreased scores relative to the fixed historical reference remain open. The preceding candidate `ef4d0ce` failed Linux, Windows and sanitizer builds ([native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52500977226)); four HVI declarations had seven instead of eight arguments, omitting the destination interrogative. The live workflow also failed. This candidate restores the distinct origin/destination arguments without deleting the original 105 fixtures, adds eight source-role frames (16 tense-specific rules) across attachment and evaluation, and adds 36 independently authored cases including four ordinary-entry cases. All 229 HV3/HVI invocations across the three touched providers were checked for argument count, not runtime behavior. No HDS decision-core, frozen implementation, scorer or dataset changes. Local Git DNS remains unavailable; native and live verification pending. No passing runtime tests or main promotion claimed. BETA_COMPLETE=false.


### Spatial/seasonal ambiguity and relation expansion — 2026-12-29 JST

Main remains `9092b97`. The prior candidate `36324ab` compiled but failed native and live CI ([native run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52511186187)): Linux valency 750/753, journey 137/140, ordinary entry 75/75. All three missing journey answers had the physical source noun “spring”. The shared role-type check treated that noun unconditionally as a season. This candidate permits the physical noun only in an explicit two-place fluid-motion frame with no temporal qualifier; the seasonal guard otherwise remains in force. Eight additional lexical frames (16 tense rules) in attachment and evaluation and 41 independently authored fixtures (including four ordinary-entry cases) extend source roles, negation and type controls. Existing failing fixtures are retained. No HDS decision-core, frozen-tree, scorer or dataset changes. Local DNS still prevents checkout; this candidate's build, runtime tests and live verification are pending, not claimed passed. BETA_COMPLETE=false.


### Source-role growth and present-tense route parity — 2026-12-29 JST

The previous candidate `48b6f284b1738146d6a1264df3ee6da4b8e5cf4b` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52520589789) (Linux 794/794 valency, 79/79 ordinary entry, 2279/2279 dialogue turns; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52520589769) succeeded. Configured optional endpoint was skipped. The new main's fixed-oracle measurement is [in progress](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52530217114); the 23 historical CoQA decreases remain open. This candidate expands four existing registered providers with 16 explicit lexical frames (32 tense definitions) and 74 independent fixtures, including eight ordinary-entry cases. Present-tense two-coordinate questions now accept destination-first polar order just as the past-tense constructor does; two fixtures check positive and negative evidence without exchanging origin and destination. No decision core, frozen implementation, evaluation inputs or scorers changed. Local checkout still fails DNS; native/live CI is required for candidate acceptance. No candidate score or passing runtime result is claimed. BETA_COMPLETE=false.


### Role growth and passive-question order — 2026-12-29 JST

The preceding candidate `07b081bb9042e5e5457d1e3c4954d4a5bd19f39f` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52530586627) (Linux 868/868 valency fixtures, 87/87 ordinary entry, 2279/2279 dialogue turns; Windows and sanitizer jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52530586608) succeeded. The [fixed-oracle run on 48b6f28](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52530217114) completed: CoQA EM 7.121382938744833%, F1 10.045822372036904%; Multi-IF pooled overall 21.317441519187376%. The 23 historical CoQA decreases remain open. This verification candidate adds 12 lexical frames (24 tense-specific rules) across four registered source-role providers and extends the shared triple-role grammar to recognize agent-first passive polar questions in singular/plural present/past without exchanging agent and patient. It adds 60 independent fixtures including 8 ordinary-entry cases. No decision core, frozen implementation, scorer or dataset changes. Local Git DNS failure was reproduced; candidate native/live verification is pending, no runtime pass or score claimed. BETA_COMPLETE=false.


### Passive coordinate questions and source-role expansion — 2026-12-30 JST

The preceding candidate `801551b8ffb362be361be5ff44ddd901d12ada32` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52541420454) (Linux 928/928 valency cases, 95/95 ordinary entry; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52541420369) succeeded; the optional configured endpoint was skipped. The [fixed-oracle run on 07b081b](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52540984984) measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, and COLLIE 2080/2080. Historical CoQA decreases (23 turns) remain open. This candidate adds eight explicit attachment and evaluation frames (16 tense-specific definitions) and extends the common triple-role question grammar to project the selected relation in passive past/present, singular/plural, with explicit agent in either supported position. It adds 44 independent fixtures, including six ordinary-entry cases. No decision-core, frozen implementation, scorer or dataset changes. Local checkout is blocked by DNS; native and live verification is pending. No candidate runtime pass or score claimed. BETA_COMPLETE=false.


### Institutional scope, motion roles and passive agent projection — 2026-12-30 JST

The preceding candidate `2fe1e18b2249980e3ae5a4dc05804c27c3d6c765` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52552575801) (Linux valency 972/972, ordinary entry 101/101; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52552575752) succeeded. The [fixed-oracle run on 801551b](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52552216632) returned CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%; the 23 historical CoQA decreases remain open. This candidate adds eight lexical frames (16 tense definitions) in compliance and journey providers, and expands passive agent question projection in the shared triple-role grammar. 57 independent fixtures including 20 ordinary-entry cases check source roles, negation, tense and agent identity. No decision-core, frozen-tree, dataset or scorer changes. Native/live candidate verification and benchmark gains are unobserved; local checkout remains unavailable due to DNS. BETA_COMPLETE=false.


### Four-coordinate voice and reusable relation growth — 2026-12-30 JST

The preceding candidate `ac4e70c827bbf8e32738d66c196b4cce2794537f` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52563329063) (Linux 1029/1029 valency cases, 121/121 ordinary entry; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52563329167) succeeded. The [fixed-oracle run on 2fe1e18](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52563071080) measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain open. This candidate extends the registered attachment, evaluation and four-coordinate providers by 24 lexical frames (48 tense rules) and expands common four-coordinate grammar for plural passive source, explicit agent projection, negation and polar questions without interchanging origin and destination. 140 independent fixtures (including 32 ordinary-entry cases) are added. Native and live verification is pending; direct local Git access again failed DNS. No decision-core, frozen-tree, dataset or scorer changes; no candidate score or runtime pass is claimed. BETA_COMPLETE=false.


### Material derivation, instrument and discourse roles — 2026-12-30 JST

The preceding candidate `493d88014ec3705aee29dee4170d9cae55d5977c` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52574745366) (Linux 1141/1141 independent valency cases, 153/153 ordinary entry; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52574745476) succeeded. [Fixed-oracle observation on ac4e70c](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52574296220) recorded CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%; 23 historical CoQA decreases remain open. This candidate adds 24 lexical frames (48 tense definitions) for material derivation, instrument and communication-recipient roles, and extends the shared triple-role grammar for passive theme questions with plural agreement. 128 independent fixtures include 28 ordinary-entry cases. Native/live candidate verification and official scores are unobserved; local checkout is blocked by DNS. No decision-core, frozen implementation, benchmark scorer or dataset changes. BETA_COMPLETE=false.


### Evidence provenance and transformation results — 2026-12-30 JST

The preceding candidate `fca7be5dd23cc7a1e830f3e42c714a29bfac4553` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52586422654) (Linux 1269/1269 independent valency cases, 181/181 ordinary entry; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52586422665) succeeded. [Fixed-oracle observation on 493d880](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52586165452) recorded CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain open. This candidate extends two existing registered providers with 24 lexical frames (48 tense-specific rules), separating source-backed provenance from transformation results without treating an attributed inference or prediction as an independently established fact. 192 added fixtures include 24 ordinary-entry cases, active and passive role extraction, fronted prepositions, explicit negation and conflicting evidence. Local checkout is blocked by DNS; native and live candidate verification and official scores are unobserved. No decision-core, frozen implementation, dataset or scorer changes. BETA_COMPLETE=false.


### Exact source contradiction and derivation expansion — 2026-12-30 JST

Candidate `5f875db3eb30d2760b223d4d2a867ea4020aae88` was not promoted: [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52596450715) reproduced 24 contradictory-source failures (1437/1461 independent cases, 205/205 ordinary entry; Windows 160/161 executables), and [live WebRun verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52596450684) failed its native regression step. The new knowledge and change frames were registered for projection but omitted from the existing exact-role contradiction and role-correction registries. This follow-up registers both domains in those shared operations, retains all failing cases, adds 12 lexical frames (24 tense rules), 86 independent provider fixtures and 14 ordinary-entry fixtures, including distinct-actor/result controls. The previous main `fca7be5` remains intact. [Fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52595951370) on that main measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain open. Native and live verification of the follow-up is pending. Local Git DNS resolution remains unavailable. No decision-core, frozen source, benchmark dataset or scorer changes. BETA_COMPLETE=false.


### Complete source role spans and new derivation frames — 2026-12-30 JST

The preceding candidate `63c81c4ca26c2aac45d8b8aeb715498e3a1b403d` was not promoted. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52607109644) reported 1560/1561 independent cases and 218/219 ordinary-entry cases; Linux, Windows and sanitizers failed, and [live WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52607109647) also failed. The 24 previous contradiction failures are no longer present in the Linux log; one ordinary answer truncates a source-bound result to its first word. The existing exact-role reconciliation now permits a strict literal prefix repair only against a unique source-bound role with an explicit request marker, rejecting another complete participant, contradictory/ambiguous sources, unrelated values and already complete answers. Two registered providers gain 12 lexical frames / 24 tense definitions for derivation and transformation; 84 provider fixtures, 12 ordinary-entry fixtures and 10 independent reconciliation fixtures are added. No previous tests are removed. Main remains `fca7be5dd23cc7a1e830f3e42c714a29bfac4553`; candidate execution and score changes are unobserved. Local Git DNS lookup failed again. No decision-core, frozen implementation, dataset or scorer changes. BETA_COMPLETE=false.


### Source transcription and result composition — 2026-12-30 JST

Candidate `33dedc7c1a61a5182bda573fa2674918df544100` was fast-forwarded to main after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52618222930) (Linux independent valency 1667/1667, ordinary entry 231/231, dialogue 2279/2279; Windows and sanitizers successful) and [live WebRun verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52618223033) succeeded. The remaining source-span regression is no longer present in that suite. The [fixed-oracle measurement of this main](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52626909948) is in progress. This candidate adds 24 lexical frames (48 tense definitions) in the existing registered knowledge and change providers, covering source quotation, reconstruction, transcription and material or document transformations. There are 168 new independent provider assertions and 24 ordinary-entry fixtures; polarity, role reversal, source provenance and contradictory evidence are tested without modifying existing cases. Local Git DNS resolution failed; candidate runtime verification is pending. No decision-core, frozen implementation, benchmark data or scorer changes. The prior CoQA decreases remain unresolved; no new benchmark score claimed. BETA_COMPLETE=false.


### Source provenance and material phase/result expansion — 2026-12-30 JST

The preceding candidate `d53dd4c693702017ac49a6d363e0e3120c1a4487` was fast-forwarded after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52627237505) (Linux independent valency 1859/1859, ordinary entry 255/255, dialogue 2279/2279; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52627237559) passed. [Fixed-oracle measurement](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52626909948) of `33dedc7` measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; the historical 23 CoQA decreases remain unresolved. This candidate adds 16 independently declared lexical frames (32 tense-specific rules) to the registered knowledge and change providers for source provenance and material/result transformations, with 112 provider assertions and 16 ordinary-entry assertions. The original fixtures and HDS decision authority are retained. Local Git DNS resolution failed; native and live verification of this candidate is pending. No decision-core, frozen implementation, benchmark data or scorer changes. BETA_COMPLETE=false.


### Source selection and result reconstruction — 2026-12-30 JST

The previous candidate `1c7c6b795359d956b4a788f2f456c570931a254f` was fast-forwarded after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52636576099) (Linux independent valency 1987/1987, ordinary entry 271/271; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52636576085) passed. The [fixed-oracle measurement](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52636284701) of `d53dd4c` measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; the 23 historical CoQA decreases remain unresolved. This candidate extends the two already registered knowledge and change providers with 24 lexical frames (48 tense-specific definitions), including high-frequency source selection, source reading/writing and reconstruction or transformation of material and documents. The 168 provider and 24 ordinary-entry fixtures independently check explicit source coordinates, polarity, voice, object role, provenance and conflicting source assertions. The existing core, frozen systems, dataset and scorers are untouched. Local Git DNS resolution failed; runtime verification of this candidate is pending and no score improvement is claimed. BETA_COMPLETE=false.


### Interpretation and institutional role expansion — 2026-12-30 JST

The previous candidate `fbdf216d9464f9fe763f6340e656c578d14e173d` was fast-forwarded after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52645760550) (Linux valency 2179/2179 and ordinary entry 295/295; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52645760561) passed. [Fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52645570222) of `1c7c6b7` measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; the historical 23 CoQA decreases remain unresolved. The current candidate extends the registered knowledge and institution providers with 16 independently specified lexical frames (32 tense-specific definitions) for source-attributed interpretation/representation and explicit institutional roles. An actor's interpretation is not an independent proof of the interpreted proposition. 112 provider fixtures and 16 ordinary-entry fixtures cover the original actor, interpreted or appointed object, declared role, tense, negation, contradiction and modal non-assertion. Local checkout failed on DNS resolution, so this candidate's execution is pending existing native/live CI. No HDS decision-core, frozen implementation, dataset or scorer changes; no new benchmark score claimed. BETA_COMPLETE=false.


### Explicit paired-role questions and ordered-list reasoning — 2026-12-30 JST

Previous candidate `2521950c0b0da96853cef8102116be73664cef29` was fast-forwarded after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52654508674) (Linux independent valency 2307/2307, ordinary entry 311/311, Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52654508688) passed. [Fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52654195533) of `fbdf216` measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; historical 23 CoQA decreases remain unresolved. With scores unchanged, this candidate expands composition rather than lexical lists: the existing respective provider handles fronted prepositions and explicit year queries while preserving source role and tense; the existing ordinal provider adds exact named-order count, inverse position, and before/after polar comparison. Only the observed ordered list licenses these results; a missing participant, reversed tense, or conflicting source cannot establish them. 20 independent provider cases and 8 ordinary-entry cases are added, retaining previous fixtures. Local checkout failed DNS; native and live CI results for the new candidate are pending. No decision-core, frozen version, dataset or scorer changes. No new score or pass claimed. BETA_COMPLETE=false.


### Exact request provenance and ordered interval operations — 2026-12-30 JST

Candidate `ba7048a` failed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52662640194) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52662640419). Linux provider 108/108, scope 78/78, ordinary 26/27; Windows 160/161. The failed explicit year question returned the correct value and source, but recorded a normalized interrogative instead of the original request. The guarded semantic route now retains the original request identity used for its proof. Respective pairing accepts equivalent explicit year questions; the ordered-list provider derives intervening cardinality and immediate adjacency only from named order, not from unobserved events. Added 14 independent provider and 12 ordinary-entry cases including reverse direction, zero interval, conflicting lists and missing operands. All prior assertions retained. Local Git checkout failed DNS; native and live execution of this revision pending. Main remains `2521950` until the candidate passes. HDS decision actor, frozen implementations, official datasets and scorers unchanged. No new score claimed. BETA_COMPLETE=false.


### Bounded history verification and source-relative cardinality — 2026-12-30 JST

The [native candidate run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52671063937) for `c4e6471` measured independent semantic providers 122/122, applicability 88/88, valency 2307/2307 and valency ordinary entry 311/311. Semantic ordinary entry was 32/39; [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52671063882) also failed its native-regression step. The seven failures start at turn 33; the ordinary test asserted unbounded history growth, whereas the runtime retains 32 turns. The assertion now requires the bounded count and exact newest input/answer, retaining all evidence, closure and negative controls. This diagnosis is source/log based; the corrected run is pending. The existing ordinal provider now counts the entries strictly before or after an identified anchor, including zero, and the respective provider supports explicit person-role interrogatives without changing the relation or tense. Added 12 independent cases and 9 ordinary-entry cases, with missing anchor, conflicting evidence and tense controls. [Official observation of main](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52662352479) confirms CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA regressions remain. Local Git DNS unavailable. Main remains `2521950` pending candidate verification; HDS decision core, frozen implementations, official data and scorers unchanged. BETA_COMPLETE=false.


### Explicit interval cardinality and exception counts — 2026-12-30 JST

Candidate `315cf62` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52678821648) (Linux semantic providers 134/134, applicability 95/95, ordinary semantic entry 48/48, valency 2307/2307; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52678821695) (all three jobs passed; optional configured-endpoint step skipped). The candidate was fast-forwarded to main. This revision distinguishes rank distance, strict intervening count and inclusive forward interval cardinality over a named ordered collection. It also derives the cardinality of explicitly named exceptions under the original predicate and opposite polarity, without inferring the size of the entire class. The existing semantic provider registry and ordinary entry remain in use. Added 12 independent provider fixtures and 9 ordinary-entry fixtures, including conflict, reversal, polarity and tense controls. Local Git DNS failed; native and live CI of this revision are pending. No decision-core, frozen implementation, official dataset or scorer changes. No new benchmark score claimed. BETA_COMPLETE=false.


### Explicit relative offsets and negative paired propositions — 2026-12-30 JST

Candidate `7173774` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52686859595) (Linux structural semantic providers 146/146, applicability 101/101, ordinary entry 57/57, independent valency 2307/2307; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52686859621) (3/3 jobs passed; optional configured endpoint skipped), then fast-forwarded to main. [Fixed-oracle observation of 315cf62](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52686619886) remains CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; historical 23 CoQA decreases remain. The new candidate adds bounded relative rank displacement with explicit direction and source coordinate, and distinguishes affirmative and negative respectively-paired propositions. Negative pairs cannot license a positive WH answer; competing paired/direct assertions are reconciled without inventing cross-pair negation. Added 14 independent semantic, 4 explicit applicability and 13 ordinary-entry fixtures, preserving the previous cases. Local Git DNS resolution failed; candidate native and live CI are pending. Existing HDS decision core, frozen implementations, official datasets and scorers unchanged. No new score or test pass claimed. BETA_COMPLETE=false.


### Explicit rank propositions and negative paired retrieval — 2026-12-30 JST

Candidate `af46d38` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52694829338) (Linux structural semantic providers 160/160, applicability 111/111, ordinary entry 70/70, independent valency 2307/2307; Windows 161/161, sanitizer passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52694829243) (3/3 jobs passed), then fast-forwarded to main. The next candidate adds affirmative and explicitly negative rank propositions over named ordered collections, and negative WH retrieval from explicitly negated paired assertions, rejecting contradictions of the selected coordinate. Both extend already registered providers; no benchmark instances or answer tables are used. Added 18 independent provider, 4 explicit scope, and 12 ordinary-entry fixtures. Existing tests retained. Local Git DNS resolution failed; native and live verification of this revision is pending. No new score or pass claimed. Decision core, frozen implementations, public boundary, datasets and official scorers unchanged. BETA_COMPLETE=false.


### Negative relation propositions and reverse negative role retrieval — 2026-12-30 JST

Candidate `ff956b2` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52703172294) (Linux independent structural semantics 178/178, applicability 124/124, ordinary entry 82/82, independent valency 2307/2307; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52703172283) (3/3 jobs passed; optional configured-endpoint step skipped), then fast-forwarded to main. [Official observation of af46d38](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52702924822) remains CoQA EM 7.121382938744833%, F1 10.045822372036904%, COLLIE 2080/2080; 23 historical CoQA decreases remain. This candidate extends the registered ordinal provider to explicitly negated order/adjacency propositions and the respective provider to reverse retrieval of a subject from an explicitly negative paired proposition, retaining polarity, tense, evidence and same-coordinate contradiction checks. Added 16 independent, 4 explicit scope and 13 ordinary-entry fixtures. No decision-core, frozen implementation, public boundary, official dataset or scorer changes. Local Git DNS failed; native/live CI of this revision pending; no new test pass or score claimed. BETA_COMPLETE=false.


### Reverse ordinal boundary and negative relation extraction — 2026-12-30 JST

Candidate `3898204` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52711719550) (Linux semantic applicability 136/136, ordinary entry 95/95, independent valency 2307/2307; Windows and sanitizer passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52711719555) (3/3 jobs passed), then fast-forwarded to main. [Fixed-oracle run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52711529466) completed: CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; historical 23 CoQA decreases remain. This candidate expands the already registered ordinal provider with reverse-indexed rank projection, explicit terminal boundaries and out-of-range rejection across competing lists; the paired-role provider now preserves explicit negation through fronted prepositions, person and temporal WH coordinates. Added 20 independent, 4 explicit scope and 14 ordinary-entry fixtures. Existing fixtures retained. Local Git DNS failed; candidate native/live verification not yet measured. No HDS core, frozen implementation, official dataset or scorer changes. BETA_COMPLETE=false.


### Reverse position, degenerate interval and typed paired location — 2026-12-30 JST

Candidate `b41ce7b` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52720845125) (Linux independent valency 2307/2307, structural semantics 214/214, applicability 150/150, ordinary entry 109/109; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52720845215) (3/3 jobs passed), then fast-forwarded to main. [Official observation of 3898204](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52720524334): CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%; 23 historical CoQA decreases remain. This candidate extends the registered ordinal provider with reverse position of an observed element, zero self-displacement and singleton inclusive intervals, and rejects competing shorter forward-rank observations. The paired-role provider supports fronted and stranded explicit location questions in both polarities, preserving the preposition and excluding temporal values. Added 21 independent provider, 5 explicit scope and 16 ordinary-entry fixtures, without changing existing fixtures. Local Git DNS failed; native/live verification of this candidate pending. HDS core, frozen versions, official datasets and scorers unchanged. No new score or test pass claimed. BETA_COMPLETE=false.


### Trailing universal exception and reverse-rank propositions — 2026-12-30 JST

Candidate `e600e02` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52730592188) (Linux independent valency 2307/2307; respective 97/97, exception 36/36, ordinal 102/102, total 235/235; applicability 168/168; ordinary entry 125/125; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52730592209) (3/3 jobs, optional configured endpoint skipped), then fast-forwarded to main. [Official b41ce7b observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52730394110): CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain. This candidate extends the existing exception provider to explicitly comma-delimited trailing exceptions over a complete universal proposition, and the ordinal provider to reverse-rank affirmative/negative propositions and zero strict-between cardinality for a repeated anchor. Existing scope, predicate, tense, polarity, proof, and conflict checks remain in use. Added 26 independent, 7 explicit scope, and 20 ordinary-entry fixtures without modifying prior fixtures. Local Git checkout failed DNS resolution; new tests and score are not yet measured. No HDS decision-core, frozen implementation, official dataset, scorer, or public-boundary changes. BETA_COMPLETE=false.


### Explicit multiword exclusion and quantified list cardinality — 2026-12-30 JST

Candidate `f7a11a5` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52740179648) (Linux independent valency 2307/2307; respective 97/97, exception 51/51, ordinal 113/113, total 261/261; applicability 192/192; ordinary entry 145/145; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52740179703) (3/3 jobs passed), then fast-forwarded to main. The new candidate separates multiword exception markers from their operands, supporting leading, medial and comma-delimited trailing "with the exception of" while retaining the original class, predicate, tense, polarity and conflict checks. The registered ordinal provider now evaluates exact, lower-bound, upper-bound and strict cardinality propositions from the named complete collection, preserving numeric operand and source scope, rejecting incompatible tense, negated collections and competing answers. Added 30 independent provider, 7 explicit scope and 23 ordinary-entry fixtures; prior cases unchanged. Local Git DNS failed; new native/live CI pending. No new benchmark score or pass claimed. HDS decision core, frozen implementations, public boundary, official datasets and scorers unchanged. BETA_COMPLETE=false.


### Partitive universal classes and closed-list membership — 2026-12-30 JST

Candidate `beb5ef4`: [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52751234710) Linux and Windows passed; Linux growth respective 97/97, exception 65/65, ordinal 129/129, total 291/291, applicability 219/219, ordinary entry 168/168, dialogue 2279/2279. Sanitizer job was cancelled and explicitly re-run; no sanitizer pass claimed. [Live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52751234769) succeeded. Main remains at `f7a11a5` pending verification. This successor expands the existing exception provider to preserve the definite class in all/each-of-the partitives, including leading, medial and trailing exclusions; the ordinal provider derives affirmative and negative membership propositions from complete, explicitly named lists, preserving definite identity, tense, polarity, source proof and conflicting-list rejection. Added 25 independent provider, 8 explicit applicability and 17 ordinary-entry fixtures without changing prior assertions. Local Git DNS failed; candidate tests and scores are not yet measured. No decision core, frozen implementation, public boundary, official data or scorer changes. BETA_COMPLETE=false.


### Membership/rank separation and partitive WH — 2026-12-30 JST

Candidate `beb5ef4` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52751234710) after the sanitizer retry and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52751234769), and was fast-forwarded to main. Successor `532d3fb` failed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52759864767) and [live verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52759864768); Linux recorded four ordinal-provider failures and three ordinary-entry failures. The membership parser accepted rank complements as parts of entity identity, conflicting with true rank propositions and spuriously refuting an unknown anchor. This successor separates definite subjects from rank complements, adds explicit listed/not-listed membership and retains existing rank and source-scope checks. The existing exception provider now handles definite partitive which/how-many queries while preserving the source class and predicate. Added 15 independent, 10 scope and 9 ordinary-entry fixtures; prior fixtures unchanged. Native and live tests for this successor are pending. Local Git DNS unavailable. No HDS decision-core, frozen implementation, public boundary, benchmark dataset or scorer changes. BETA_COMPLETE=false.


### Explicit exclusion relations and strict rank verbs — 2026-12-31 JST

Candidate `288fdec` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52770065443) (Linux independent valency 2307/2307; respective 97/97, exception 83/83, ordinal 151/151, total 331/331; applicability 263/263; ordinary entry 194/194; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52770065355) (3/3 jobs, optional configured endpoint skipped), then fast-forwarded to main. This candidate expands the registered exception provider with explicit excluding/other-than boundaries, retaining the original class, predicate, tense, polarity and evidence-conflict checks. The registered ordinal provider recognizes precede/follow and explicit immediate variants as strict rank relations, including reflexive negative controls; no elapsed-time inference. Added 23 independent provider, 10 explicit applicability and 19 ordinary-entry fixtures, retaining existing tests. Local Git DNS failed; new native and live verification pending. No new benchmark score claimed. HDS decision core, frozen implementations, publication boundary, benchmark data and scorers unchanged. BETA_COMPLETE=false.


### Negative universal quantifiers and rank paraphrases — 2026-12-31 JST

Candidate `70bae0a` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52780687189) (Linux respective 97/97, exception 94/94, ordinal 163/163, total 354/354; applicability 290/290; ordinary entry 213/213; dialogue 2279/2279; Windows and sanitizer passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52780687153) (3/3 jobs passed), and was fast-forwarded to main. This successor extends the registered exception provider with negative class quantifiers (no plural class / none of the definite class) using a same-length original-coordinate view and explicit polarity normalization, rejecting double negatives. The registered ordinal provider expands scoped adjacent and comparative rank relations and their WH projection without inferring elapsed time. Added 28 independent, 8 explicit scope and 22 ordinary-entry fixtures; prior tests retained. Local Git DNS failed; new native/live results pending, no new score claimed. HDS decision core, frozen implementations, public boundary, official datasets and scorers unchanged. BETA_COMPLETE=false.


### Exception scope repair and rank relation expansion — 2026-12-31 JST

Candidate `27bec29` is not accepted: [C17 verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52791513007) failed on Linux, Windows and sanitizers, with the explicit double-negative exception scope assertion failing (Windows 160/161 suites). [Live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52791512982) failed in the native regression step; general-index-live and windows-local passed. Main remains `70bae0a`. The successor separates recognition of an unsupported double-negative exception from authorization of evidence, adds the singular negative universal nobody, expands explicit direct-adjacency verb and rank WH forms, and retains the original failing assertion. Added 13 independent provider, 4 scope and 9 ordinary-entry fixtures. No benchmark answers, scorer, dataset, decision core, frozen implementation or publication-boundary changes. Local Git DNS failed; native and live verification of the successor is pending. The completed [main CoQA measurement](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52791004291) retains EM 7.1214% and F1 10.0458%, with 23 regressed turns relative to the recorded baseline. BETA_COMPLETE=false.


### Singular negative classes and scoped rank/count paraphrases — 2026-12-31 JST

Candidate `8c02e92` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52803087640) (Linux independent valency 2307/2307; respective 97/97, exception 113/113, ordinal 185/185, total 395/395; applicability 334/334; ordinary entry 244/244; dialogue 2279/2279; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52803087613) (3/3 jobs passed). Fast-forward to main was verified before this construction. Main [official measurement](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52812537631) was in progress at observation. This successor expands the existing exception provider with singular negative class quantification, retaining agreement, polarity and original coordinates, and explicit save-for exclusion markers within the universal clause. The existing ordinal provider accepts scoped existential cardinality questions, strict intervening-element counts and verb-based rank projections without implying elapsed time or changing the collection. Added 25 independent provider, 7 explicit scope and 15 ordinary-entry fixtures; existing assertions retained. Both providers keep their existing normal entry and evidence contracts. Local Git DNS failed; successor native/live tests are pending, no new benchmark score or test pass claimed. HDS decision core, frozen implementations, publication boundary, benchmark data and scorers unchanged. BETA_COMPLETE=false.


### Explicit quantified exclusions and composition of ordered collections — 2026-12-31 JST

Candidate `810cfbe` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52812977632) (Linux independent valency 2307/2307, respective 97/97, exception 127/127, ordinal 196/196, total 420/420, applicability 360/360, ordinary entry 259/259, dialogue 2279/2279; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52812977219) (3/3 jobs passed); main fast-forward verified. [Official observation of 8c02e92](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52812537631): CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain. This candidate extends the existing exception provider with explicit no-one and not-a-single quantifiers, remapping shortened token-view spans to original source coordinates, and explicit excepting/sole-exception markers. The ordinal provider adds complete ordered-list composition predicates, explicit negated composition as a denial, typed entry/item/element WH and element counts. Added 24 independent, 8 explicit scope and 15 ordinary-entry fixtures; prior cases retained. Local Git DNS failed; candidate native/live results pending, no new score or pass claimed. No decision core, frozen source, publication-boundary, official data or scorer changes. BETA_COMPLETE=false.


### Explicit totals and event-denominator composition — 2026-12-31 JST

Candidate `6dc06a5` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52824184268) (Linux independent valency 2307/2307, respective 97/97, exception 140/140, ordinal 207/207, total 444/444, applicability 383/383, ordinary semantic entry 274/274, numeric 56/56 and numeric ordinary entry 10/10; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52824184289) (3/3 jobs passed; optional configured endpoint skipped). Its fast-forward to main was verified. The [official measurement of 810cfbe](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52823794669) still gives CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%; 23 historical CoQA decreases remain. This successor broadens existing numeric providers rather than adding more exception/rank cases: exact total qualifiers and dozen units in ratio operands, fronted out-of/among cardinalities, explicit all scope and bounded single past-predicate subset counts. The original source coordinates, group, event and tense are retained; approximate, conflicting and incompatible counts remain ineligible. Added 21 independent and 6 ordinary-entry cases; retained prior tests. Existing registered providers and HDS authority are unchanged. Local Git DNS failed; native/live results for the new candidate remain pending. No benchmark answer embedding, scorer, dataset, frozen implementation or publication-boundary changes. BETA_COMPLETE=false.


### Comparative predicate placement and explicit denominator totals — 2026-12-31 JST

Candidate `7b9b053` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52833674050) (Linux numeric providers 77/77, numeric ordinary entry 16/16, valency 2307/2307, semantic applicability 383/383, semantic ordinary entry 274/274; Windows and sanitizers passed). Its [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52833674077) had two successful jobs and one general-index failure: transport returned five sources but none were the requested WinHttpOpen documentation. The failed job was requeued; main remains at `6dc06a5` pending live evidence, and this successor retains the candidate's changes. The [official comparison of 6dc06a5](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52833277811) reports CoQA EM 7.121382938744833%, F1 10.045822372036904%, 23 historical decreases; Multi-IF overall 21.317441519187376%; COLLIE official checker reports 2080 instances and no errors. The new work expands two registered numeric providers: comparative degree following the action (by what percent), explicit compared-with/to reference, exact denominator totals, portion requests, and singular copular tense coordinates. Retains source/action/entity/tense checks and prior cases. Added 18 independent and 7 ordinary-entry tests; new candidate results pending, no pass or score claimed. Local Git DNS remains unavailable. No HDS decision core, frozen implementation, publication-boundary, benchmark data or scorer changes. BETA_COMPLETE=false.

### Absolute cardinality differences and explicit event objects — 2026-12-31 JST

Candidate `6b8ff4d` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52843345137) (Linux numeric 95/95, numeric ordinary entry 23/23, independent valency 2307/2307, semantic applicability 383/383, semantic ordinary entry 274/274; Windows and sanitizer jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52843345107) (3/3 successful jobs). The previous live failure was cleared in [the rerun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52833674077). Main was fast-forwarded to 6b8ff4d and its HEAD verified. This successor extends the registered ratio provider with absolute more/fewer cardinality differences, including a zero reference count where subtraction is defined, while preserving actor, event, tense, entity type, direction and both source coordinates. The registered part/whole provider expands past-event subset questions to an explicit nominal object; group, predicate and object remain bound, and conflicting or incompatible observations remain ineligible. Added 18 independent and 8 ordinary-entry fixtures; all previous fixtures retained. No new pass or benchmark score is claimed before execution. Local checkout unavailable because github.com DNS resolution failed; native/live CI is the verification route. HDS decision core, frozen implementations, public boundary, dataset and scorer unchanged. BETA_COMPLETE=false.


### Comparative auxiliary inversion and present-event subset coordinates — 2026-12-31 JST

Candidate `be59b29` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52853112480) (Linux numeric 113/113, numeric ordinary entry 31/31, dialogue 2279/2279; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52853112441) (3/3 successful jobs). Main fast-forward was verified. [Official observation of 6b8ff4d](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52852857332) remains CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain. This successor expands the registered ratio provider with comparative auxiliary inversion and explicit affirmative do-support, retaining actor/action/type/tense and both source coordinates. The part/whole provider admits unambiguous plural-present event predicates with exact source matching and explicit object preservation, rejecting ambiguous base/past forms. Added 22 independent and 9 ordinary-entry fixtures; prior fixtures retained. Local Git DNS failed; native/live verification of this successor is pending. No new pass or benchmark score claimed. HDS decision core, frozen implementations, public boundary, datasets and scorers unchanged. BETA_COMPLETE=false.


### Source-bound event disambiguation and post-verbal absolute comparisons — 2026-12-31 JST

Candidate `c8f319e` failed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52862689520) (Linux and Windows numeric providers 133/135, ordinary entry 40/40; Windows 160/161 suites; sanitizer job failed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52862689478) (2/3 jobs; network-enabled native suite stopped on the same two numeric cases, not a demonstrated transport outage). Main remains `be59b29`. Its [official observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52862403144) reports CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain. The two failing modified-object event cases remain intact. Static analysis identifies competing predicate boundaries when an object modifier also has a verb sense; this candidate projects each eligible boundary separately, requires a complete exact group/action/object/source match and rejects multiple evidenced interpretations or contradictory counts. The registered ratio provider also accepts post-verbal absolute differences and explicit comparative connectors, preserving reference direction and both proofs. Added 19 independent and 8 ordinary-entry fixtures (including both previously failing scenarios at the ordinary entry). Local Git DNS resolution failed again. Native/live results for this successor are pending; no new pass or score is claimed. HDS decision core, frozen implementations, publication boundary, benchmark datasets and scorers unchanged. BETA_COMPLETE=false.


### Explicit relative-clause cohorts and repeated comparison actions — 2026-12-31 JST

Candidate `3263d89` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52870251808) (Linux numeric 154/154, numeric ordinary entry 48/48; Linux, Windows and sanitizer jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52870251825) (3/3 jobs). The two-commit fast-forward to main was performed with the prior main SHA as the expected reference and main was re-read. This successor expands the existing ratio provider with type-before-comparative questions and explicit repeated reference actions, requiring consistent actor, verb, tense and type. The part/whole provider adds explicit relative-clause subset coordinates with a written comma, exact cohort and complete event/property evidence, retaining contradictory-count rejection. Added 19 independent and 6 ordinary-entry fixtures. Prior cases, decision core, frozen implementations, publication boundary, official datasets and scorers unchanged. Local Git access failed DNS resolution; candidate native/live CI and new official results are not yet observed. BETA_COMPLETE=false.


### Fully stated comparison clauses and requested cohort cardinality — 2026-12-31 JST

Candidate `5f26d07` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52878658500) (Linux numeric 173/173, ordinary entry 54/54; Windows and sanitizer jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52878658390) (3/3 jobs); main fast-forward and HEAD re-read succeeded. This successor extends the registered comparison provider to fully stated reference clauses with repeated counted objects, preserving action, tense, actor, object and source coordinates; the part/whole provider binds an explicit cohort cardinality in the request and rejects conflicting source totals. Added 24 independent and 10 ordinary-entry cases, including negative and contradictory evidence. Existing fixtures retained. Local Git DNS resolution failed; new candidate native/live verification is pending. No new benchmark or test pass claimed. HDS decision core, frozen implementations, public boundary, official datasets and scorers unchanged. BETA_COMPLETE=false.

### Score-directed broad capability expansion — 2026-12-31 JST

Base `94bf7c3341537262af07f8456486d2523657862e`. Fixed-oracle results, rather than specialized module counts, identify capability gaps. The construction makes independent additions in (1) eight-language instruction ownership, lexical, boundary, positional, layout and successive-turn conjunction parsing; (2) multi-axis surface realization including Unicode case allocation, protected punctuation, and section/paragraph/list composition; (3) source-independent practical draft generation in nine languages, with missing factual coordinates retained as placeholders; (4) broad role, nominal, copular, adjunct, coordinated and contextual question projection over the original passage. A failed draft representation retains the unaccepted underlying content for explicit subsequent presentation operations, not as a confirmed source or published result. Uncertain, contradictory and non-actual propositions do not provide affirmative source evidence.

See [local evidence](evidence/score-driven-20261231/local.json) for exact fixed dataset/checker measurements and independent verification. Earlier construction increments that did not move the benchmark are not credited as benchmark improvement. The HDS decision core, frozen implementations, official datasets and scorer are unchanged. Completion remains unmet.

## Direct source scope and preposed artifact coordinates — 2026-12-31 JST

Verification candidate based on main `a5ff6ba164d6353f421145dafffc43fb89647e1a`: source-profile nominal, age and existential quantity fallback now check original source offsets and reject quoted, attributed, conditional or explicitly negated coordinates before offering them to HDS. A trailing ASCII possessive apostrophe no longer opens quotation scope. Practical artifact generation preserves explicitly marked preposed subjects in Japanese and Hindi; Chinese beneficiary/topic coordinates are separated from the creation verb and possessive particle. Existing registered ordinary-entry integration and HDS decision authority are retained. Added eight independent reading assertions, six independent author assertions and one ordinary-entry assertion. Native and live verification are queued; no candidate benchmark or regression pass is claimed. Local Git checkout remains unavailable due to DNS. No change to the frozen editions, decision core, datasets or scorers. BETA_COMPLETE=false.


## Temporal coordinates and quoted/command scope — 2026-12-31 JST

Successor of verification candidate `a055ee1`. Extend existing registered source-profile and practical-author providers: preserve paired multilingual quotation scope (guillemets and Japanese brackets), reject mismatched explicit age/property tense, parse explicitly delimited preposed purpose/topic in six languages, and separate explicit presentation controls from the topic. Add eleven independent reading, six independent writing, and one ordinary-entry writing assertion. Existing HDS decision authority, frozen implementations, official data and scorers remain unchanged. Previous candidate native verification passed; live HTTPS explicit search failed with HTTP 200 invalid search response and has been retried independently. New candidate verification pending; no new measured benchmark or regression success claimed. Local Git DNS failure persists. BETA_COMPLETE=false.


## Existential time and quoted topic ownership — 2026-12-31 JST

The previous verification revision `25ec233185d367865418acef671e36d3d0a66981` was fast-forwarded to main after successful native Windows/Linux/sanitizer and actual WebRun CI ([native](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52908739821), [live](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52908739844)); optional configured search was skipped. This new candidate extends the existing registered reading and authoring providers: existential quantities preserve explicit source tense, clause-final age transitions retain their temporal coordinate, quoted topics retain original punctuation, and multilingual presentation-control boundaries remain separate from artifact subjects. Added 10 independent reading, 7 independent authoring and one ordinary-entry authoring assertion. No official benchmark result for the new candidate is claimed; local checkout remains unavailable due to DNS. Existing HDS decision authority, frozen implementations, public boundary, datasets and scorers are unchanged. BETA_COMPLETE=false.


## Terminal control boundaries and nearest existential time — 2026-12-31 JST

Candidate `740b1999200fa44a45a0a01b8c77164bec7b1439` failed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52915865001) and [network-enabled verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52915864972). Linux logs identify six failed author assertions: the lexical control list required a trailing space even at sentence punctuation or end of input. This successor recognizes a terminal control at a lexical boundary, preserves quoted operands and avoids treating a format-only complement as a subject. The existing source-profile provider binds existential tense to the nearest explicit predicate, recognizes intervening temporal adverbs and explicit past/future existential forms, and extends nominal count projection to future interrogatives. Eight author and six reading assertions added; prior assertions retained. Both providers retain their existing ordinary entry registration. Local Git DNS resolution failed; candidate tests and full regressions are pending. Main `25ec233185d367865418acef671e36d3d0a66981` independently measured [fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52915548948): CoQA EM 7.334335462858574%, F1 10.26593296418808%, 122 improvements and 23 decreases against the fixed baseline; Multi-IF 28.40578455940933%, COLLIE 2080/2080. The candidate has no measured improvement yet; previous measured scores are not carried forward as new results. Decision core, frozen editions, official datasets/scorers and publication boundary unchanged. BETA_COMPLETE=false.


## Temporal property and artifact coordinates — 2026-12-31 JST

Candidate `58ad2321e7114a7a0fccc0eec43ee8736cea1aaa` was fast-forwarded to main after successful [native C17 verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52923581189) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52923581216). Linux author checks 72/72, ordinary entry 9/9 and draft retention 1/1; configured-endpoint optional search skipped. This successor extends existing ordinary-entry source and author providers with explicit inverted existential temporal adverbs and prospective frames, past perfect existence, future copular property questions and assertions, multilingual topic relations, whitespace-tolerant control boundaries, and additional layout-control vocabulary separated from artifact content. Added 11 independent reading, 10 independent author and one ordinary-entry assertion. The candidate is not measured yet. Local Git DNS failed; native and live CI remain required. Decision core, frozen implementations, dataset/scorer and publication boundary unchanged. BETA_COMPLETE=false.


## Quote-safe command separators and prospective possession — 2026-12-31 JST

The previous candidate `d8eb3ee9268024fb97e07247cff77543db848851` failed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52931252765) and [network-enabled verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52931252751). Linux author checks 79/82, ordinary entry 10/10 and draft retention 1/1. Whitespace-normalized control matching crossed synthetic spaces in masked quotation operands; this successor requires real source whitespace at each separator and preserves the quoted topic. Also normalizes explicit multilingual topic-relation whitespace, adds layout-boundary expressions in six languages, and extends the registered source-profile provider for inverted past-perfect existence, prospective possession and adverb-bearing copular property coordinates. Ten independent author, nine independent reading and one ordinary-entry author assertions added, with all prior assertions retained. Existing main `58ad2321e7114a7a0fccc0eec43ee8736cea1aaa` passed native and live verification; its [fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52930952638) completed (official rounded CoQA EM 7.3%, F1 10.3%; Multi-IF 28.40578455940933%; COLLIE 2080/2080). Local checkout remains unavailable due to DNS; new candidate regression and benchmark results are not yet established. Existing decision authority, frozen editions, public boundary, datasets and scorers are unchanged. BETA_COMPLETE=false.


## Existential route ownership and nominal owner alignment — 2026-12-31 JST

Previous candidate `6c7e7322724bd3fbc44e68dc4e4b912758507710` failed [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52939558332) and [network-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52939558412). Linux author tests passed 92/92, ordinary entry 11/11 and draft retention 1/1; source reading failed cases 153, 157 and 159. This successor prevents generic copular quantity projection from bypassing the existing source-aware existential route, matches article-bearing source owners after the explicit property relation, and supports past-perfect nominal value requests. The author provider uses its quote-aware whitespace matcher for preposed topics and extends six languages' format boundaries; this does not itself establish complete formatting compliance. Eight reading, nine author and one ordinary-entry assertions added, prior failures retained. Local checkout still fails DNS; candidate native and live tests pending. Main remained `58ad2321e7114a7a0fccc0eec43ee8736cea1aaa` at construction start. No changed decision core, frozen implementation, benchmark data/scorer or publication boundary. BETA_COMPLETE=false.


## Explicit source roles across four domains — 2026-12-31 JST

Previous candidate `924e1e1e699320dc0b1333958ecda7d9b5fd6410` was fast-forwarded to main after successful [native C17 CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52947863924) and [live WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52947863911); Linux source-profile 178/178, practical author 101/101, ordinary author 12/12, draft retention 1/1 and dialogue 2279/2279. This successor extends four existing ordinary-entry source-role capability providers with 33 nonduplicate lexical frames (66 past/present rules): attachment 9, evaluation 7, journey 9, compliance 8. It adds 132 independent source-role cases and 16 ordinary-entry cases including explicit negation and contradictory source assertions. These are invented assertions, not benchmark examples or answers. Role source, intended action and actual consequence remain distinct; no change to decision core, frozen systems, public boundary, official benchmark data or scorer. Local Git checkout remains unavailable due to DNS; candidate native/live tests and fixed-oracle impact are not yet established. BETA_COMPLETE=false.


## Explicit prospective role coordinates — 2026-12-31 JST

Previous candidate `a87e5d469a34b6620db706cd13ad9df2440e64bb` was fast-forwarded to main after [native C17](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52956137326) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52956137471) success (Linux valency 2455/2455, ordinary valency 327/327). This successor adds two reusable future-tense role grammar constructors, for transitive active/passive and two-coordinate intransitive events. Thirty-two explicit prospective frames are connected through four existing providers (attachment, evaluation, compliance, journey). A future claim is not evidence of past or present completion. Added 248 independent source assertions and 16 ordinary-entry assertions, including negative and contradictory future evidence and tense mismatches. These are invented source assertions, not benchmark inputs. Decision authority, frozen implementations, datasets and official scorers are unchanged. Local Git checkout remains unavailable due to DNS; candidate verification and fixed-oracle impact are pending. BETA_COMPLETE=false.


## Prospective polarity and explicit role repair — 2026-12-31 JST

Candidate 87e0b288 failed the native valency suite (2653/2719; ordinary entry 341/343; Windows 164/165 test executables). The common valency request gate omitted the explicitly supported future auxiliary “will”; it now admits that token without admitting other modalities. A marked prospective role may correct a compatibility answer equal to the explicitly bound source agent, only after unique independent source projection and existing conflict checks. Preserve all original failed assertions. Extend passive prospective coordinate patterns and four existing providers with 16 additional independently defined frames, plus 121 independent/ordinary assertions. Latest official main a87e5d4: CoQA EM 7.334335%, F1 10.265933%, Multi-IF 28.405785%, COLLIE 2080/2080 ([fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52964114204)); unchanged from previous measured revision. Local Git DNS resolution still fails; candidate native/live CI and benchmark impact pending. No decision-core, frozen implementation, public boundary, benchmark data or scorer changes. BETA_COMPLETE=false.


## Prospective constructor compilation repair and coverage — 2026-12-31 JST

Candidate `d4b91c5` failed all three native and all three live-WebRun jobs. Linux reported a missing terminating string quote in `chat_hds_valency_forms.h:104`; the quote is restored. The prospective journey constructor also admits the explicit reversed destination question. Four existing capability domains acquire 27 additional prospective frames from their existing independently declared lexical frames. Added 116 source assertions and 4 ordinary-entry assertions with positive, negative and contradictory source evidence. Previous failed assertions are preserved. A standalone C17 macro fixture passed six assertions; full native/live regression and official scores remain unverified for this candidate. Local Git DNS remains unavailable. No changes to HDS decision authority, frozen implementations, datasets or scorers. BETA_COMPLETE=false.
