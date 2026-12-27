/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_valency.h"

typedef enum {
    PROVIDER_ONLY,
    CHAT_TARGET,
    CHAT_HAZARD,
    CHAT_HAZARD_LIST,
    CHAT_POLAR,
    CHAT_UNRESOLVED,
    CHAT_CONFLICT,
} ChatExpectation;

typedef struct {
    const char *body;
    const char *question;
    const char *answer;
    const char *proof;
    bool polar;
    ChatExpectation chat;
} ProtectionCase;

typedef struct {
    const char *values[2];
    const char *proofs[2];
} HazardPair;

static const HazardPair frost_and_hail = {
    {"frost", "hail"},
    {"Tovin protected the seedlings from frost.", "Tovin protected the seedlings from hail."}
};

static const HazardPair rain_and_dust = {
    {"rain", "dust"},
    {"Mave protected the clay tiles from rain.", "Mave protected the clay tiles from dust."}
};

static const ProtectionCase cases[] = {
    {"The windows were open. Neris protected the ink drawings from salt spray.",
     "What did Neris protect from salt spray?", "the ink drawings",
     "Neris protected the ink drawings from salt spray.", false, CHAT_TARGET},
    {"The windows were open. Neris protected the ink drawings from salt spray.",
     "What did Neris protect the ink drawings from?", "salt spray",
     "Neris protected the ink drawings from salt spray.", false, CHAT_HAZARD},
    {"The glaziers shield the painted panels from direct sunlight.",
     "What do the glaziers shield from direct sunlight?", "the painted panels",
     "The glaziers shield the painted panels from direct sunlight.", false, CHAT_TARGET},
    {"The glaziers shield the painted panels from direct sunlight.",
     "What do the glaziers shield the painted panels from?", "direct sunlight",
     "The glaziers shield the painted panels from direct sunlight.", false, CHAT_HAZARD},
    {"Tovin sheltered the seedlings from freezing rain.",
     "From what did Tovin shelter the seedlings?", "freezing rain",
     "Tovin sheltered the seedlings from freezing rain.", false, CHAT_HAZARD},
    {"The reservoir was insulated from cold air by Senna.",
     "What did Senna insulate from cold air?", "The reservoir",
     "The reservoir was insulated from cold air by Senna.", false, CHAT_TARGET},
    {"Yulen safeguards the printed maps from water damage.",
     "What does Yulen safeguard the printed maps from?", "water damage",
     "Yulen safeguards the printed maps from water damage.", false, CHAT_HAZARD},
    {"Neris protected the ink drawings from salt spray.",
     "Did Neris protect the ink drawings from salt spray?", "一致",
     "Neris protected the ink drawings from salt spray.", true, CHAT_POLAR},
    {"Neris did not protect the ink drawings from salt spray.",
     "Did Neris protect the ink drawings from salt spray?", "反証",
     "Neris did not protect the ink drawings from salt spray.", true, CHAT_POLAR},
    {"Neris did not protect the ink drawings from salt spray.",
     "What did Neris protect the ink drawings from?", NULL, NULL, false, CHAT_UNRESOLVED},
    {"Neris protected the ink drawings.",
     "What did Neris protect the ink drawings from?", NULL, NULL, false, CHAT_UNRESOLVED},
    {"Neris protected the ink drawings from salt spray.",
     "What did Neris protect the printed maps from?", NULL, NULL, false, CHAT_UNRESOLVED},
    {"Tovin protected the seedlings from frost. Tovin protected the seedlings from hail.",
     "What did Tovin protect the seedlings from?", NULL, NULL, false, CHAT_HAZARD_LIST},
    {"Tovin protected the seedlings from frost. Tovin did not protect the seedlings from frost.",
     "Did Tovin protect the seedlings from frost?", NULL, NULL, false, CHAT_UNRESOLVED},
    {"Senna might insulate the reservoir from cold air.",
     "What did Senna insulate the reservoir from?", NULL, NULL, false, CHAT_UNRESOLVED},
    {"Neris protected the ink drawings against salt spray.",
     "What did Neris protect the ink drawings against?", "salt spray",
     "Neris protected the ink drawings against salt spray.", false, PROVIDER_ONLY},
    {"Tovin shielded the seedlings against frost.",
     "What did Tovin shield the seedlings against?", "frost",
     "Tovin shielded the seedlings against frost.", false, PROVIDER_ONLY},
    {"Senna defended the garden against soil erosion.",
     "What did Senna defend the garden against?", "soil erosion",
     "Senna defended the garden against soil erosion.", false, PROVIDER_ONLY},
    {"Neris protected the ink drawings against salt spray.",
     "What did Neris protect the ink drawings from?", NULL, NULL, false, PROVIDER_ONLY},
};

static const ProtectionCase polarity_controls[] = {
    {"Tovin protected the seedlings from frost. Tovin did not protect the seedlings from frost.",
     "What did Tovin protect the seedlings from?", NULL, NULL, false, CHAT_UNRESOLVED},
    {"Tovin protected the seedlings from frost. Tovin did not protect the seedlings from hail.",
     "What did Tovin protect the seedlings from?", "frost",
     "Tovin protected the seedlings from frost.", false, CHAT_HAZARD},
};

static const struct {
    ProtectionCase test;
    const HazardPair *hazards;
} source_identity_controls[] = {
    {{"Tovin did not protect the seedlings from frost. Tovin protected the seedlings from frost.",
      "What did Tovin protect the seedlings from?", NULL, NULL, false, CHAT_CONFLICT}, NULL},
    {{"Tovin protected the seedlings from frost. Tovin did not protect a seedling from frost.",
      "What did Tovin protect the seedlings from?", "frost",
      "Tovin protected the seedlings from frost.", false, CHAT_HAZARD}, NULL},
    {{"Neris protected the lantern from salt spray. Neris did not protect a lantern from salt spray.",
      "What did Neris protect the lantern from?", "salt spray",
      "Neris protected the lantern from salt spray.", false, CHAT_HAZARD}, NULL},
    {{"Senna shielded the painted panels from the cold drafts. Senna did not shield the painted panels from the cold draft.",
      "What did Senna shield the painted panels from?", "the cold drafts",
      "Senna shielded the painted panels from the cold drafts.", false, CHAT_HAZARD}, NULL},
    {{"Neris did not protect the lantern from salt spray. Neris protected a lantern from salt spray. "
      "Neris protected the lantern from salt spray.",
      "What did Neris protect the lantern from?", NULL, NULL, false, CHAT_CONFLICT}, NULL},
    {{"Galen protected the seedlings from the paint. Galen did not protect the paint from the seedlings.",
      "What did Galen protect the seedlings from?", "the paint",
      "Galen protected the seedlings from the paint.", false, CHAT_HAZARD}, NULL},
    {{"Mave protected the clay tiles from rain. Mave protected the clay tiles from dust.",
      "What did Mave protect the clay tiles from?", NULL, NULL, false, CHAT_HAZARD_LIST}, &rain_and_dust},
    {{"Yulen protected the framed maps from dust.",
      "What did Yulen protect framed maps from?", "dust",
      "Yulen protected the framed maps from dust.", false, CHAT_HAZARD}, NULL},
};

static bool check_provider(const Knowledge *knowledge, const ProtectionCase *test)
{
    HmGraph graph = {.body = test->body};
    Evidence evidence = {0};
    bool polar = false;
    bool ok = hm_valency_project(knowledge, &graph, test->question, &evidence, &polar);
    const MdDecisionEvidence *first = evidence.e;
    ok = ok && (test->answer ?
         evidence.n == 1 && polar == test->polar &&
         !strcmp(first->value, test->answer) &&
         !strcmp(first->document, test->proof) &&
         !strcmp(first->version, "hds-valency-catalog-v1") :
         !evidence.n);
    if (!ok) {
        fprintf(stderr, "provider: %s | %s -> %s, proof: %s\n", test->body,
                test->question, evidence.n ? first->value : "(none)",
                evidence.n ? first->document : "(none)");
    }
    evidence_free(&evidence);
    return ok;
}

static bool same_hazard(const char *answer, const char *hazard)
{
    if (hm_same(answer, hazard)) {
        return true;
    }
    char marked[96];
    const int length = snprintf(marked, sizeof marked, "from %s", hazard);
    return length > 0 && (size_t)length < sizeof marked && hm_same(answer, marked);
}

static bool both_hazards(const char *answer, const HazardPair *hazards)
{
    const char *separator = strchr(answer, ',');
    const size_t width = separator ? 1u : 5u;
    if (!separator) {
        separator = strstr(answer, " and ");
    }
    if (!separator) {
        return false;
    }
    char *first = chat_slice(answer, (size_t)(separator - answer));
    const char *second = separator + width;
    const bool ok = first &&
        ((same_hazard(first, hazards->values[0]) && same_hazard(second, hazards->values[1])) ||
         (same_hazard(first, hazards->values[1]) && same_hazard(second, hazards->values[0])));
    free(first);
    return ok;
}

static bool same_proof_span(const char *span, size_t length, const char *proof)
{
    const size_t full = strlen(proof);
    return (length == full || (length + 1 == full && proof[full - 1] == '.')) &&
           !memcmp(span, proof, length);
}

static bool chat_proof(const ProtectionCase *test, const ResultSet *accepted, const char *answer,
                       const HazardPair *hazards)
{
    const char *first = hazards ? hazards->proofs[0] : test->proof;
    unsigned found = 0;
    for (size_t i = 0; i < accepted->n; ++i) {
        const ResultItem *item = &accepted->items[i];
        if (item->kind != RESULT_SOURCE_ANSWER || !item->supplied ||
            !chat_equal(item->value, answer) || !hm_source_valid(test->body, item->document)) {
            return false;
        }
        const char *span = item->document;
        while (*span) {
            const char *end = strchr(span, '\n');
            const size_t length = end ? (size_t)(end - span) : strlen(span);
            if (same_proof_span(span, length, first)) {
                found |= 1u;
            } else if (hazards && same_proof_span(span, length, hazards->proofs[1])) {
                found |= 2u;
            } else {
                return false;
            }
            span += length + (end != NULL);
        }
    }
    return accepted->complete && found == (hazards ? 3u : 1u);
}

static bool chat_answer(const ProtectionCase *test, const char *answer, const HazardPair *hazards)
{
    switch (test->chat) {
    case CHAT_TARGET:
        return hm_same(answer, test->answer);
    case CHAT_HAZARD:
        return same_hazard(answer, test->answer);
    case CHAT_HAZARD_LIST:
        return hazards && both_hazards(answer, hazards);
    case CHAT_POLAR:
        return chat_equal(answer, !strcmp(test->answer, "一致") ? "Yes" : "No");
    default:
        return false;
    }
}

static bool check_chat(MdChat *chat, const ProtectionCase *test, const HazardPair *hazards)
{
    ChatBuf input = {0};
    MdChatReply reply = {0};
    bool ok = cb_fmt(&input, "Passage: %s\nQuestion: %s", test->body, test->question) &&
              md_chat_turn(chat, input.s, &reply);
    const ResultSet *accepted = &chat->reading_index.accepted;
    ok = ok && reply.decision_actions && !reply.web_searches;
    if (test->chat == CHAT_UNRESOLVED || test->chat == CHAT_CONFLICT) {
        ok = ok && !reply.resolved && !accepted->n;
        if (test->chat == CHAT_CONFLICT) {
            ok = ok && reply.text && strstr(reply.text, "conflicting evidence");
        }
    } else {
        ok = ok && reply.resolved && reply.text && chat_answer(test, reply.text, hazards) &&
             chat_proof(test, accepted, reply.text, hazards);
    }
    if (!ok) {
        fprintf(stderr, "chat: %s | %s -> %s, resolved=%d, actions=%zu, proof: %s\n",
                test->body, test->question, reply.text ? reply.text : "(none)",
                reply.resolved, reply.decision_actions,
                accepted->n && accepted->items[0].document ?
                accepted->items[0].document : "(none)");
    }
    md_chat_reply_free(&reply);
    free(input.s);
    return ok;
}

int main(void)
{
    const MdChatConfig config = {
        .knowledge_path = "data/knowledge.tsv",
        .vocabulary_path = "data/vocabulary.tsv",
    };
    MdChat *chat = md_chat_open(&config);
    if (!chat) {
        return 2;
    }

    size_t provider_pass = 0;
    size_t chat_pass = 0;
    size_t chat_count = 0;
    const size_t count = sizeof cases / sizeof *cases;
    for (size_t i = 0; i < count; ++i) {
        provider_pass += check_provider(&chat->knowledge, &cases[i]);
        if (cases[i].chat != PROVIDER_ONLY) {
            ++chat_count;
            const HazardPair *hazards = cases[i].chat == CHAT_HAZARD_LIST ? &frost_and_hail : NULL;
            chat_pass += check_chat(chat, &cases[i], hazards);
        }
    }
    size_t controls_pass = 0;
    const size_t controls = sizeof polarity_controls / sizeof *polarity_controls;
    for (size_t i = 0; i < controls; ++i) {
        controls_pass += check_provider(&chat->knowledge, &polarity_controls[i]);
        controls_pass += check_chat(chat, &polarity_controls[i], NULL);
    }
    size_t identity_pass = 0;
    const size_t identity_count = sizeof source_identity_controls / sizeof *source_identity_controls;
    for (size_t i = 0; i < identity_count; ++i) {
        const ProtectionCase *test = &source_identity_controls[i].test;
        const bool expected_conflict = test->chat == CHAT_CONFLICT;
        const bool conflict = hm_valency_protection_conflict(&chat->knowledge, test->body, test->question);
        if (conflict != expected_conflict) {
            fprintf(stderr, "source identity: %s | %s, conflict=%d expected=%d\n",
                    test->body, test->question, conflict, expected_conflict);
        }
        identity_pass += conflict == expected_conflict;
        identity_pass += check_provider(&chat->knowledge, test);
        identity_pass += check_chat(chat, test, source_identity_controls[i].hazards);
    }
    md_chat_close(chat);
    printf("protection valency: provider %zu/%zu, ordinary chat %zu/%zu, polarity controls %zu/%zu\n",
           provider_pass, count, chat_pass, chat_count, controls_pass, 2 * controls);
    printf("protection source identity controls: %zu/%zu (guard, provider, ordinary chat)\n",
           identity_pass, 3 * identity_count);
    return provider_pass == count && chat_pass == chat_count && controls_pass == 2 * controls &&
           identity_pass == 3 * identity_count ? 0 : 1;
}
