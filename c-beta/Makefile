.DEFAULT_GOAL := all
CC ?= cc
CFLAGS ?= -O2 -std=c17 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS ?= -Iinclude
WEB ?= 1
ifeq ($(WEB),1)
CPPFLAGS += -DMD_WITH_CURL $(shell pkg-config --cflags libcurl)
WEBLIBS = $(shell pkg-config --libs libcurl)
endif
CHAT = build/chat_hds_valency_change.o build/chat_hds_valency_communication.o build/chat_hds_valency_creation.o build/chat_hds_valency_exchange.o build/chat_hds_valency_institution.o build/chat_hds_valency_knowledge.o build/chat_hds_valency_movement.o build/chat_hds_valency_nature.o build/chat_hds_valency_physical.o build/chat_hds_valency_purpose.o build/chat_hds_valency_quad.o build/chat_hds_valency_social.o build/chat_hds_valency_time.o build/chat_hds_valency_transfer.o build/chat_hds_catalog_properties1.o build/chat_hds_catalog_properties2.o build/chat_hds_catalog_properties3.o build/chat_hds_catalog_properties4.o build/chat_hds_catalog.o build/chat_hds_catalog_identity.o build/chat_hds_catalog_social.o build/chat_hds_catalog_place.o build/chat_hds_catalog_artifact.o build/chat_hds_catalog_transfer.o build/chat_hds_catalog_activity.o build/chat_hds_catalog_communication.o build/chat_hds_catalog_state.o build/chat_hds_catalog_knowledge.o build/chat_hds_catalog_phrasal.o build/chat_hds_catalog_institution.o build/chat_hds_catalog_nature.o build/chat_hds_source_coordinate.o build/chat_hds_semantic_flow.o build/chat_hds_polar_compound.o build/chat_hds_relation_chain.o build/chat_hds_polar_growth.o build/chat_hds_meaning.o build/chat_hds_relation_view.o build/chat_hds_relation_kinship.o build/chat_hds_relations.o build/chat_hds_context.o build/chat_hds_context_bind.o build/chat_hds_projection.o build/chat_hds_reading.o build/chat_hds_nominal.o build/chat_hds_event.o build/chat_text.o build/chat_knowledge.o build/chat_lexicon.o build/chat_language.o build/chat_semantic.o build/chat_surface.o build/chat_translate.o build/chat_morph.o build/chat_openverb.o build/chat_event.o build/chat_explain.o build/chat_compose.o build/chat_docplan.o build/chat_task.o build/chat_content.o build/chat_author.o build/chat_reading.o build/chat_read_retrieval.o build/chat_context_expand.o build/chat_grounded_reason.o build/chat_read_dispatch.o build/chat_document_overview.o build/chat_temporal_reason.o build/chat_read_paraphrase.o build/chat_quote_roles.o build/chat_spatial_reason.o build/chat_semantic_polar.o build/chat_source_reference.o build/chat_numeric_truth.o build/chat_broad_extract.o build/chat_broad_polar.o build/chat_discourse_expand.o build/chat_read_explanation.o build/chat_read_query_projection.o build/chat_read_source_projection.o build/chat_read_wide_dispatch.o build/chat_read_registry.o build/chat_next_relation_lists.o build/chat_next_infer_state.o build/chat_next_discourse_dialogue.o build/chat_next_entity_composition.o build/chat_next_causal_link.o build/chat_next_discourse_clause.o build/chat_next_manner.o build/chat_exp_context_attribute.o build/chat_exp_context_binding.o build/chat_exp_context_ellipsis.o build/chat_exp_extract_adjunct.o build/chat_exp_extract_description.o build/chat_exp_extract_frame.o build/chat_exp_extract_reason.o build/chat_exp_polar_clause.o build/chat_exp_polar_event.o build/chat_exp_polar_reference.o build/chat_exp_query_lexical.o build/chat_exp_query_repair.o build/chat_exp_route.o build/chat_exp_source_view.o build/chat_exp_extract_measure.o build/chat_exp_polar_quantified.o build/chat_exp_typography.o build/chat_exp_context_anchor.o build/chat_exp_polar_class.o build/chat_exp2_context_choice.o build/chat_exp2_context_compare.o build/chat_exp2_context_coreference.o build/chat_exp2_context_nominal.o build/chat_exp2_context_pair.o build/chat_exp2_context_polar.o build/chat_exp2_extract_actions.o build/chat_exp2_extract_circumstance.o build/chat_exp2_extract_modifier.o build/chat_exp2_extract_parallel.o build/chat_exp2_extract_paraphrase.o build/chat_exp2_extract_possession.o build/chat_exp2_extract_predicate.o build/chat_exp2_extract_splitquote.o build/chat_exp2_polar_actuality.o build/chat_exp2_polar_boolean.o build/chat_exp2_polar_counterfactual.o build/chat_exp2_polar_order.o build/chat_exp2_polar_particle.o build/chat_exp2_query_coordinates.o build/chat_exp2_source_parenthesis.o build/chat_exp2_context_collective.o build/chat_exp2_polar_time.o build/chat_exp3_context_event.o build/chat_exp3_context_history.o build/chat_exp3_context_transfer.o build/chat_exp3_extract_causalchain.o build/chat_exp3_extract_classification.o build/chat_exp3_extract_total.o build/chat_exp3_polar_frequency.o build/chat_exp3_polar_measure.o build/chat_exp3_polar_space.o build/chat_exp3_legacy_wide.o build/chat_exp4_ctx_action.o build/chat_exp4_ctx_confirm.o build/chat_exp4_ctx_parallel.o build/chat_exp4_ctx_quote.o build/chat_exp4_ctx_referent.o build/chat_exp4_ctx_scope.o build/chat_exp4_ctx_sequence.o build/chat_exp4_polar_alignment.o build/chat_exp4_polar_contrast.o build/chat_exp4_polar_existence.o build/chat_exp4_polar_privation.o build/chat_exp4_polar_projection.o build/chat_exp4_route.o build/chat_exp5_route.o build/chat_exp6_wh_conjunction.o build/chat_exp6_wh_count.o build/chat_exp6_wh_difference.o build/chat_exp5_query_embed.o build/chat_exp5_wh_classfield.o build/chat_exp5_wh_calendar.o build/chat_exp5_polar_continuity.o build/chat_exp5_role_correction.o build/chat_exp5_polar_inverse.o build/chat_exp5_wh_reduced.o build/chat_exp5_wh_quantity.o build/chat_exp5_wh_duration.o build/chat_exp5_wh_causal.o build/chat_exp5_wh_attribute.o build/chat_exp5_ref_quote.o build/chat_exp5_ref_possessive.o build/chat_exp5_ref_ellipsis.o build/chat_exp5_ref_definite.o build/chat_exp5_ref_chain.o build/chat_exp5_polar_universal.o build/chat_exp5_polar_location.o build/chat_exp5_polar_kinship.o build/chat_exp4_source_apposition.o build/chat_exp4_source_coordination.o build/chat_exp4_source_participle.o build/chat_exp4_source_subordinate.o build/chat_exp4_source_views.o build/chat_exp4_wh_alias.o build/chat_exp4_wh_complement.o build/chat_exp4_wh_event.o build/chat_exp4_wh_frames.o build/chat_exp4_wh_nominal.o build/chat_next_assertion.o build/chat_next_partial_context.o build/chat_next_discourse_activity.o build/chat_next_discourse_anchor.o build/chat_next_discourse_followup.o build/chat_next_discourse_projection.o build/chat_next_infer_compare.o build/chat_next_infer_conditional.o build/chat_next_infer_logic.o build/chat_next_infer_quantities.o build/chat_next_infer_time.o build/chat_next_relation_nominal.o build/chat_next_relation_relative.o build/chat_next_relation_roles.o build/chat_next_relation_structured.o build/chat_read_completeness.o build/chat_semantic_query.o build/chat_explanation_composition.o build/chat_source_continuity.o build/chat_polar_semantic_graph.o build/chat_document_semantics.o build/chat_read_clause_views.o build/chat_read_scope.o build/chat_polar_frame.o build/chat_polar_verbframe.o build/chat_semantic_retrieval.o build/chat_discourse_reformulate.o build/chat_read_report.o build/chat_read_request_forms.o build/chat_polar_inference.o build/chat_nominal_relations.o build/chat_reference_alignment.o build/chat_event_chain.o build/chat_broad_choice.o build/chat_read_composition.o build/chat_quantity_reason.o build/chat_request.o build/chat_revision.o build/chat_logic.o build/chat_relation.o build/chat_plan.o build/chat_narrative.o build/chat_scene.o build/chat_passage.o build/chat_compute.o build/chat_web.o build/chat_http.o build/chat_retrieve.o build/chat_contract.o build/chat_form.o build/chat_unicode.o build/chat_lexical.o build/chat_docgraph.o build/chat_converse.o build/chat_meaning.o build/chat_sessionfact.o build/chat_concept.o build/chat_textplan.o build/chat_discussion.o build/chat_deliberate.o build/chat_goalplan.o build/chat_infer.o build/chat_categorical.o build/chat_ground.o build/chat_synthesis.o build/chat_writeplan.o build/chat_prose.o build/chat_constraintgen.o build/chat_runtime.o
CHAT += build/chat_hds_valency_protection.o
CHAT += build/chat_hds_valency_attachment.o build/chat_hds_valency_evaluation.o build/chat_hds_valency_compliance.o build/chat_hds_valency_journey.o build/chat_growth_route.o build/chat_growth_ratio.o build/chat_growth_partwhole.o build/chat_growth_respective.o build/chat_growth_exception.o build/chat_growth_ordinal.o build/chat_growth_reciprocal.o build/chat_growth_pair_source.o build/chat_growth_pair_context.o
CHAT += build/chat_score_author.o build/chat_score_reading.o
CHAT += build/chat_ja_quant_parse.o build/chat_ja_quant_measure.o build/chat_ja_quant_set.o build/chat_ja_quant_time.o build/chat_ja_read_scope.o build/chat_ja_read_lexical.o build/chat_ja_read_event.o build/chat_ja_read_nominal.o build/chat_ja_read_existential.o build/chat_ja_read_project.o build/chat_ja_read_route.o
CHAT += build/chat_ja_instruction.o build/chat_ja_instruction_count.o build/chat_ja_instruction_literal.o build/chat_ja_artifact_schema.o build/chat_ja_artifact_parse.o build/chat_ja_artifact_render.o
CHAT += build/chat_ja_knowledge.o build/chat_ja_knowledge_parse.o build/chat_ja_knowledge_matrix.o build/chat_ja_knowledge_render.o build/chat_ja_knowledge_hierarchy.o build/chat_ja_knowledge_select.o
CHAT += build/chat_ja_transform.o build/chat_ja_transform_parse.o build/chat_ja_transform_classify.o build/chat_ja_transform_records.o build/chat_ja_surface.o
CHAT += build/chat_ja_graph_logic.o build/chat_ja_graph_parse.o build/chat_ja_graph_relations.o build/chat_ja_graph_route.o build/chat_ja_graph_space.o build/chat_ja_discourse_compound.o build/chat_ja_discourse_condition.o build/chat_ja_discourse_core.o build/chat_ja_discourse_graph.o build/chat_ja_discourse_projection.o build/chat_ja_discourse_quote.o build/chat_ja_discourse_reference.o build/chat_ja_formula.o build/chat_ja_formula_engineering.o build/chat_ja_formula_parse.o build/chat_ja_formula_physics.o
CHAT += build/chat_ja_work.o build/chat_ja_work_argument.o build/chat_ja_work_compare.o build/chat_ja_work_cover.o build/chat_ja_work_network.o build/chat_ja_work_parse.o build/chat_ja_work_resource.o build/chat_ja_work_responsibility.o build/chat_ja_work_schedule.o build/chat_ja_work_state.o build/chat_ja_work_trace.o build/chat_ja_story.o build/chat_ja_story_catalog.o build/chat_ja_story_parse.o build/chat_ja_story_scene.o build/chat_ja_story_voice.o build/chat_ja_table_filter.o build/chat_ja_table_join.o build/chat_ja_table_operate.o build/chat_ja_table_parse.o build/chat_ja_table_query.o build/chat_ja_table_route.o
CHAT += build/chat_ja_morphx_conjugate.o build/chat_ja_morphx_frame.o build/chat_ja_morphx_lexicon.o build/chat_ja_morphx_project.o build/chat_ja_morphx_relative.o
CHAT += build/chat_ja_work_path.o build/chat_ja_work_match.o build/chat_ja_work_knapsack.o build/chat_ja_work_linear.o build/chat_ja_work_probability.o build/chat_ja_work_regression.o
CHAT += build/chat_ja_grammar_parse.o build/chat_ja_grammar_verb.o build/chat_ja_grammar_adjective.o build/chat_ja_grammar_honor.o build/chat_ja_grammar_route.o build/chat_ja_formula_extended_mechanics.o build/chat_ja_formula_extended_field.o build/chat_ja_formula_extended_thermal.o
CHAT += build/chat_u_discourse_base.o build/chat_u_discourse_bridge.o build/chat_u_discourse_conditions.o build/chat_u_discourse_context.o build/chat_u_discourse_correction.o build/chat_u_discourse_description.o build/chat_u_discourse_edges.o build/chat_u_discourse_history.o build/chat_u_discourse_identity.o build/chat_u_discourse_paths.o build/chat_u_discourse_named_graph.o build/chat_u_discourse_query.o build/chat_u_discourse_referents.o build/chat_u_discourse_route.o build/chat_u_discourse_sequence.o build/chat_u_discourse_temporal.o build/chat_u_event.o build/chat_u_event_attr.o build/chat_u_event_lex.o build/chat_u_event_nominal.o build/chat_u_event_observe.o build/chat_u_event_phrase.o build/chat_u_event_project.o build/chat_u_event_query.o build/chat_u_event_relative.o build/chat_u_event_roles.o build/chat_u_event_scope.o build/chat_u_event_terms.o build/chat_u_event_tokens.o build/chat_u_gen.o build/chat_u_gen_pipeline.o build/chat_u_gen_conditions.o build/chat_u_gen_domain.o build/chat_u_gen_ground.o build/chat_u_gen_layout.o build/chat_u_gen_messages.o build/chat_u_gen_number.o build/chat_u_gen_order.o build/chat_u_gen_parse.o build/chat_u_gen_roles.o build/chat_u_gen_select.o build/chat_u_gen_semantic.o build/chat_u_gen_text.o build/chat_u_gen_transform.o build/chat_u_gen_units.o build/chat_u_gen_writer.o build/chat_u_gen_writer_parse.o build/chat_u_quant_coverage.o build/chat_u_quant_order.o build/chat_u_quant_parallel.o build/chat_u_quant_parse.o build/chat_u_quant_query.o build/chat_u_quant_reduce.o build/chat_u_quant_route.o build/chat_u_quant_schema.o build/chat_u_quant_select.o build/chat_u_quant_source.o build/chat_u_quant_threshold.o build/chat_u_quant_zero.o
.PHONY: all test clean
build/chat_runtime.o build/chat_u_discourse_base.o build/chat_u_discourse_bridge.o build/chat_u_discourse_conditions.o build/chat_u_discourse_context.o build/chat_u_discourse_correction.o build/chat_u_discourse_description.o build/chat_u_discourse_edges.o build/chat_u_discourse_history.o build/chat_u_discourse_identity.o build/chat_u_discourse_paths.o build/chat_u_discourse_named_graph.o build/chat_u_discourse_query.o build/chat_u_discourse_referents.o build/chat_u_discourse_route.o build/chat_u_discourse_sequence.o build/chat_u_discourse_temporal.o build/chat_u_event.o build/chat_u_event_attr.o build/chat_u_event_lex.o build/chat_u_event_nominal.o build/chat_u_event_observe.o build/chat_u_event_phrase.o build/chat_u_event_project.o build/chat_u_event_query.o build/chat_u_event_relative.o build/chat_u_event_roles.o build/chat_u_event_scope.o build/chat_u_event_terms.o build/chat_u_event_tokens.o build/chat_u_gen.o build/chat_u_gen_pipeline.o build/chat_u_gen_conditions.o build/chat_u_gen_domain.o build/chat_u_gen_ground.o build/chat_u_gen_layout.o build/chat_u_gen_messages.o build/chat_u_gen_number.o build/chat_u_gen_order.o build/chat_u_gen_parse.o build/chat_u_gen_roles.o build/chat_u_gen_select.o build/chat_u_gen_semantic.o build/chat_u_gen_text.o build/chat_u_gen_transform.o build/chat_u_gen_units.o build/chat_u_gen_writer.o build/chat_u_gen_writer_parse.o build/chat_u_quant_coverage.o build/chat_u_quant_order.o build/chat_u_quant_parallel.o build/chat_u_quant_parse.o build/chat_u_quant_query.o build/chat_u_quant_reduce.o build/chat_u_quant_route.o build/chat_u_quant_schema.o build/chat_u_quant_select.o build/chat_u_quant_source.o build/chat_u_quant_threshold.o build/chat_u_quant_zero.o: src/chat_u_discourse.h src/chat_u_discourse_private.h src/chat_u_event.h src/chat_u_gen.h src/chat_u_gen_private.h src/chat_u_quant.h
all: build/libminidora-port.a build/libminidora-decision.a build/libminidora-chat.a build/minidora-chat
build:
	mkdir -p build
build/.web-$(WEB): | build
	rm -f build/.web-0 build/.web-1
	touch $@
build/port.o: src/移植.c include/移植.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/value.o: src/値.c include/値.h include/移植.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/state.o: src/状態.c src/観測施工.inc src/判断包装.inc src/Unicode15-casefold.inc include/判断.h include/駆動.h include/状態.h include/値.h include/移植.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/libminidora-port.a build/libminidora-decision.a: build/port.o build/value.o build/state.o
	$(AR) rcs $@ $^
build/chat_exp5_ref_chain.o build/chat_exp5_ref_definite.o build/chat_exp5_ref_ellipsis.o build/chat_exp5_ref_possessive.o build/chat_exp5_ref_quote.o: src/chat_exp5_ref_private.h
build/chat_exp5_polar_continuity.o build/chat_exp5_polar_inverse.o build/chat_exp5_polar_universal.o build/chat_exp5_polar_location.o build/chat_exp5_polar_kinship.o: src/chat_exp5_polar_private.h

build/chat_growth_ratio.o build/chat_growth_partwhole.o: src/chat_growth_number.h
build/chat_growth_respective.o build/chat_growth_exception.o build/chat_growth_ordinal.o: src/chat_growth_semantic_private.h
build/chat_growth_reciprocal.o build/chat_growth_pair_source.o build/chat_growth_pair_context.o: src/chat_growth_pairs.h

build/chat_contract.o build/chat_ja_instruction.o build/chat_ja_instruction_count.o build/chat_ja_instruction_literal.o: src/chat_ja_instruction.h
build/chat_ja_artifact_schema.o build/chat_ja_artifact_parse.o build/chat_ja_artifact_render.o: src/chat_ja_artifact.h
build/chat_ja_knowledge.o build/chat_ja_knowledge_parse.o build/chat_ja_knowledge_matrix.o build/chat_ja_knowledge_render.o build/chat_ja_knowledge_hierarchy.o build/chat_ja_knowledge_select.o build/chat_runtime.o: src/chat_ja_knowledge.h
build/chat_ja_transform.o build/chat_ja_transform_parse.o build/chat_ja_transform_classify.o build/chat_ja_transform_records.o build/chat_ja_surface.o build/chat_runtime.o build/chat_surface.o: src/chat_ja_transform.h
build/chat_ja_graph_logic.o build/chat_ja_graph_parse.o build/chat_ja_graph_relations.o build/chat_ja_graph_route.o build/chat_ja_graph_space.o build/chat_runtime.o: src/chat_ja_graph.h
build/chat_ja_discourse_compound.o build/chat_ja_discourse_condition.o build/chat_ja_discourse_core.o build/chat_ja_discourse_graph.o build/chat_ja_discourse_projection.o build/chat_ja_discourse_quote.o build/chat_ja_discourse_reference.o build/chat_runtime.o: src/chat_ja_discourse_private.h
build/chat_ja_formula.o build/chat_ja_formula_engineering.o build/chat_ja_formula_parse.o build/chat_ja_formula_physics.o build/chat_runtime.o: src/chat_ja_formula.h

build/chat_ja_quant_parse.o build/chat_ja_quant_measure.o build/chat_ja_quant_set.o build/chat_ja_quant_time.o build/chat_ja_read_route.o: src/chat_ja_quant.h
build/chat_ja_read_scope.o build/chat_ja_read_lexical.o build/chat_ja_read_event.o build/chat_ja_read_nominal.o build/chat_ja_read_existential.o build/chat_ja_read_project.o build/chat_ja_read_route.o: src/chat_ja_read_private.h

build/chat_ja_work.o build/chat_ja_work_argument.o build/chat_ja_work_compare.o build/chat_ja_work_cover.o build/chat_ja_work_network.o build/chat_ja_work_parse.o build/chat_ja_work_resource.o build/chat_ja_work_responsibility.o build/chat_ja_work_schedule.o build/chat_ja_work_state.o build/chat_ja_work_trace.o build/chat_runtime.o: src/chat_ja_work.h src/chat_ja_transform.h

build/chat_ja_story.o build/chat_ja_story_catalog.o build/chat_ja_story_parse.o build/chat_ja_story_scene.o build/chat_ja_story_voice.o build/chat_runtime.o: src/chat_ja_story.h src/chat_ja_transform.h

build/chat_ja_table_filter.o build/chat_ja_table_join.o build/chat_ja_table_operate.o build/chat_ja_table_parse.o build/chat_ja_table_query.o build/chat_ja_table_route.o build/chat_runtime.o: src/chat_ja_table.h src/chat_ja_quant.h

build/chat_ja_morphx_conjugate.o build/chat_ja_morphx_frame.o build/chat_ja_morphx_lexicon.o build/chat_ja_morphx_project.o build/chat_ja_morphx_relative.o build/chat_runtime.o: src/chat_ja_morphx_private.h src/chat_ja_read_private.h

build/chat_ja_work_path.o build/chat_ja_work_match.o build/chat_ja_work_knapsack.o build/chat_ja_work_linear.o build/chat_ja_work_probability.o build/chat_ja_work_regression.o: src/chat_ja_work.h src/chat_ja_transform.h

build/chat_ja_grammar_parse.o build/chat_ja_grammar_verb.o build/chat_ja_grammar_adjective.o build/chat_ja_grammar_honor.o build/chat_ja_grammar_route.o build/chat_runtime.o: src/chat_ja_grammar.h src/chat_ja_morphx_private.h
build/chat_ja_formula_extended_mechanics.o build/chat_ja_formula_extended_field.o build/chat_ja_formula_extended_thermal.o: src/chat_ja_formula.h

build/chat_%.o: src/chat_%.c src/chat_internal.h src/chat_lexicon.h src/chat_semantic.h src/chat_event.h src/chat_openverb.h src/chat_discourse.h src/chat_task.h src/chat_content.h src/chat_author.h src/chat_reading.h src/chat_hds_meaning.h src/chat_hds_catalog.h src/chat_hds_valency.h src/chat_hds_valency_forms.h src/chat_next_infer_private.h src/chat_next_discourse.h src/chat_exp_context_private.h src/chat_exp_extract_private.h src/chat_exp_polar_private.h src/chat_exp_repair.h src/chat_exp2_context_private.h src/chat_exp2_extract_private.h src/chat_exp4_ctx_private.h src/chat_exp4_polar_private.h src/chat_exp4_source_private.h src/chat_exp4_wh_private.h src/chat_exp3_legacy_scope.inc src/chat_exp3_legacy_lane.inc src/chat_next_relation_private.h src/chat_request.h src/chat_revision.h src/chat_relation.h src/chat_plan.h src/chat_narrative.h src/chat_scene.h src/chat_retrieve.h src/chat_contract.h src/chat_unicode.h src/chat_unicode_data.h src/chat_lexical.h src/chat_lexical_data.h src/chat_docgraph.h src/chat_converse.h src/chat_meaning.h src/chat_sessionfact.h src/chat_concept.h src/chat_textplan.h src/chat_discussion.h src/chat_deliberate.h src/chat_goalplan.h src/chat_infer.h src/chat_categorical.h src/chat_ground.h src/chat_synthesis.h src/chat_writeplan.h include/対話.h include/判断.h build/.web-$(WEB) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/libminidora-chat.a: $(CHAT)
	$(AR) rcs $@ $^
build/minidora-chat: build/chat_main.o build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/port-test: tests/移植試験.c build/libminidora-port.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -o $@
build/value-test: tests/値試験.c build/libminidora-port.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -o $@
build/state-test: tests/状態試験.c build/libminidora-port.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -o $@
build/chat-test: tests/chat_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/modular-reading-test: tests/modular_reading_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/reading-expansion-test: tests/reading_expansion_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/broad_extract_test: tests/broad_extract_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/broad_polar_test: tests/broad_polar_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/discourse_expand_test: tests/discourse_expand_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/wide_reading_test: tests/wide_reading_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/wide_runtime_test: tests/wide_runtime_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/event_chain_test: tests/event_chain_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/broad_choice_test: tests/broad_choice_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/reading_composition_test: tests/reading_composition_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/reference_alignment_test: tests/reference_alignment_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/polar_inference_test: tests/polar_inference_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/nominal_relations_test: tests/nominal_relations_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/polar_frame_test: tests/polar_frame_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/polar_verbframe_test: tests/polar_verbframe_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/semantic_retrieval_test: tests/semantic_retrieval_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/discourse_reformulate_test: tests/discourse_reformulate_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/report_projection_test: tests/report_projection_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/request_forms_test: tests/request_forms_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/expanded_semantics_runtime_test: tests/expanded_semantics_runtime_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/polar_semantic_graph_test: tests/polar_semantic_graph_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/document_semantics_test: tests/document_semantics_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/clause_views_test: tests/clause_views_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/read_scope_test: tests/read_scope_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/semantic_views_runtime_test: tests/semantic_views_runtime_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/source_continuity_test: tests/source_continuity_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/raw_completion_test: tests/raw_completion_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/partial_runtime_test: tests/partial_runtime_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/semantic_query_test: tests/semantic_query_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/explanation_composition_test: tests/explanation_composition_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_assertion_test: tests/next_assertion_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_discourse_activity_test: tests/next_discourse_activity_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_discourse_test: tests/next_discourse_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_infer_conditional_test: tests/next_infer_conditional_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_infer_test: tests/next_infer_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_relation_structured_test: tests/next_relation_structured_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_relation_test: tests/next_relation_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_partial_context_test: tests/next_partial_context_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_runtime_test: tests/next_runtime_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_relation_lists_test: tests/next_relation_lists_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_infer_state_test: tests/next_infer_state_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_discourse_dialogue_test: tests/next_discourse_dialogue_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_entity_composition_test: tests/next_entity_composition_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_causal_link_test: tests/next_causal_link_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_discourse_clause_test: tests/next_discourse_clause_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/next_manner_test: tests/next_manner_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_context_binding_test: tests/exp_context_binding_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_context_ellipsis_test: tests/exp_context_ellipsis_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_extract_adjunct_test: tests/exp_extract_adjunct_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_extract_frame_test: tests/exp_extract_frame_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_polar_clause_test: tests/exp_polar_clause_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_polar_event_test: tests/exp_polar_event_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_polar_reference_test: tests/exp_polar_reference_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_context_attribute_test: tests/exp_context_attribute_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_repair_test: tests/exp_repair_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_context_anchor_test: tests/exp_context_anchor_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_extract_description_test: tests/exp_extract_description_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_extract_measure_test: tests/exp_extract_measure_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_extract_reason_test: tests/exp_extract_reason_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_polar_quantified_test: tests/exp_polar_quantified_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp_polar_class_test: tests/exp_polar_class_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_context_choice_test: tests/exp2_context_choice_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_context_compare_test: tests/exp2_context_compare_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_context_coreference_test: tests/exp2_context_coreference_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_context_nominal_test: tests/exp2_context_nominal_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_context_pair_test: tests/exp2_context_pair_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_context_polar_test: tests/exp2_context_polar_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_extract_actions_test: tests/exp2_extract_actions_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_extract_circumstance_test: tests/exp2_extract_circumstance_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_extract_modifier_test: tests/exp2_extract_modifier_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_extract_parallel_test: tests/exp2_extract_parallel_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_extract_paraphrase_test: tests/exp2_extract_paraphrase_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_extract_possession_test: tests/exp2_extract_possession_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_extract_predicate_test: tests/exp2_extract_predicate_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_extract_splitquote_test: tests/exp2_extract_splitquote_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_polar_actuality_test: tests/exp2_polar_actuality_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_polar_boolean_test: tests/exp2_polar_boolean_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_polar_counterfactual_test: tests/exp2_polar_counterfactual_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_polar_order_test: tests/exp2_polar_order_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_polar_particle_test: tests/exp2_polar_particle_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_query_coordinates_test: tests/exp2_query_coordinates_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_source_parenthesis_test: tests/exp2_source_parenthesis_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_context_collective_test: tests/exp2_context_collective_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_polar_time_test: tests/exp2_polar_time_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp2_runtime_test: tests/exp2_runtime_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_context_event_test: tests/exp3_context_event_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_context_history_test: tests/exp3_context_history_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_context_transfer_test: tests/exp3_context_transfer_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_extract_causalchain_test: tests/exp3_extract_causalchain_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_extract_classification_test: tests/exp3_extract_classification_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_extract_total_test: tests/exp3_extract_total_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_polar_frequency_test: tests/exp3_polar_frequency_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_polar_measure_test: tests/exp3_polar_measure_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_polar_space_test: tests/exp3_polar_space_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp3_legacy_lane_test: tests/exp3_legacy_lane_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_ctx_action_test: tests/exp4_ctx_action_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_ctx_confirm_test: tests/exp4_ctx_confirm_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_ctx_parallel_test: tests/exp4_ctx_parallel_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_ctx_quote_test: tests/exp4_ctx_quote_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_ctx_referent_test: tests/exp4_ctx_referent_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_ctx_sequence_test: tests/exp4_ctx_sequence_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_polar_test: tests/exp4_polar_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_source_views_test: tests/exp4_source_views_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_wh_test: tests/exp4_wh_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_ctx_scope_test: tests/exp4_ctx_scope_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp4_ctx_runtime_test: tests/exp4_ctx_runtime_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/exp5_query_test: tests/exp5_query_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@

build/exp5_wh_test: tests/exp5_wh_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@

build/exp5_runtime_test: tests/exp5_runtime_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@

build/exp5_ref_test: tests/exp5_ref_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@

build/exp5_wh_extra_test: tests/exp5_wh_extra_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@

build/exp5_polar_test: tests/exp5_polar_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@

build/exp6_conjunction_test: tests/exp6_conjunction_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@

build/exp6_wh_test: tests/exp6_wh_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@

build/c23_source_coordinate_test build/c23_document_meaning_test build/c23_narrative_quote_test build/c23_semantic_reconstruction_test build/c22_semantic_flow_test build/c22_wh_semantics_test build/c22_context_semantics_test build/c22_causal_semantics_test build/hds_entity_identity_growth_test build/hds_wh_growth_test build/hds_mental_report_growth_test build/hds_quantity_growth_test build/discourse_growth_test build/narrative_roles_growth_test build/hds_relation_chain_test build/hds_polar_growth_test build/hds_spatial_state_test build/hds_source_continuity_test build/hds_paraphrase_requests_test build/hds_activity_collection_test build/hds_condition_time_test build/hds_quote_records_test build/hds_lists_composition_test build/hds_runtime_growth_test build/hds_adopted_context_test build/hds_report_test build/hds_causal_projection_test build/hds_logic_test build/hds_causal_adapter_test build/hds_quantity_compare_test build/hds_docgraph_adapter_test build/hds_relations_test build/hds_context_test build/hds_projection_test build/hds_nominal_test build/hds_event_test build/hds_reading_test: build/%: tests/%.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@

build/c24_catalog_test: tests/c24_catalog_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/protection_valency_test: tests/protection_valency_test.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
build/growth_numeric_test build/valency_growth_test build/growth_semantic_test build/growth_context_test build/score_author_test build/score_reading_test build/score_contract_realize_test build/score_contract_parse_test: build/%: tests/%.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
test: build/protection_valency_test build/growth_numeric_test build/valency_growth_test build/growth_semantic_test build/growth_context_test build/score_author_test build/score_reading_test build/score_contract_realize_test build/score_contract_parse_test
test: all build/c24_catalog_test build/c23_source_coordinate_test build/c23_document_meaning_test build/c23_narrative_quote_test build/c23_semantic_reconstruction_test build/c22_semantic_flow_test build/c22_wh_semantics_test build/c22_context_semantics_test build/c22_causal_semantics_test build/hds_entity_identity_growth_test build/hds_wh_growth_test build/hds_mental_report_growth_test build/hds_quantity_growth_test build/discourse_growth_test build/narrative_roles_growth_test build/hds_relation_chain_test build/hds_polar_growth_test build/hds_spatial_state_test build/hds_source_continuity_test build/hds_paraphrase_requests_test build/hds_activity_collection_test build/hds_condition_time_test build/hds_quote_records_test build/hds_lists_composition_test build/hds_runtime_growth_test build/hds_adopted_context_test build/hds_report_test build/hds_causal_projection_test build/hds_logic_test build/hds_causal_adapter_test build/hds_quantity_compare_test build/hds_docgraph_adapter_test build/hds_relations_test build/hds_context_test build/hds_projection_test build/hds_nominal_test build/hds_event_test build/hds_reading_test build/exp6_wh_test build/exp6_conjunction_test build/exp5_polar_test build/exp5_wh_extra_test build/exp5_ref_test build/exp5_runtime_test build/exp5_wh_test build/exp5_query_test build/exp4_ctx_runtime_test build/exp4_ctx_scope_test build/exp4_ctx_action_test build/exp4_ctx_confirm_test build/exp4_ctx_parallel_test build/exp4_ctx_quote_test build/exp4_ctx_referent_test build/exp4_ctx_sequence_test build/exp4_polar_test build/exp4_source_views_test build/exp4_wh_test build/exp3_legacy_lane_test build/exp3_polar_space_test build/exp3_polar_measure_test build/exp3_polar_frequency_test build/exp3_extract_total_test build/exp3_extract_classification_test build/exp3_extract_causalchain_test build/exp3_context_transfer_test build/exp3_context_history_test build/exp3_context_event_test build/exp2_runtime_test build/exp2_polar_time_test build/exp2_context_collective_test build/exp2_source_parenthesis_test build/exp2_query_coordinates_test build/exp2_polar_particle_test build/exp2_polar_order_test build/exp2_polar_counterfactual_test build/exp2_polar_boolean_test build/exp2_polar_actuality_test build/exp2_extract_splitquote_test build/exp2_extract_predicate_test build/exp2_extract_possession_test build/exp2_extract_paraphrase_test build/exp2_extract_parallel_test build/exp2_extract_modifier_test build/exp2_extract_circumstance_test build/exp2_extract_actions_test build/exp2_context_polar_test build/exp2_context_pair_test build/exp2_context_nominal_test build/exp2_context_coreference_test build/exp2_context_compare_test build/exp2_context_choice_test build/exp_polar_class_test build/exp_polar_quantified_test build/exp_extract_reason_test build/exp_extract_measure_test build/exp_extract_description_test build/exp_context_anchor_test build/exp_repair_test build/exp_context_attribute_test build/exp_polar_reference_test build/exp_polar_event_test build/exp_polar_clause_test build/exp_extract_frame_test build/exp_extract_adjunct_test build/exp_context_ellipsis_test build/exp_context_binding_test build/next_entity_composition_test build/next_causal_link_test build/next_discourse_clause_test build/next_manner_test build/next_relation_lists_test build/next_infer_state_test build/next_discourse_dialogue_test build/next_runtime_test build/next_partial_context_test build/next_assertion_test build/next_discourse_activity_test build/next_discourse_test build/next_infer_conditional_test build/next_infer_test build/next_relation_structured_test build/next_relation_test build/semantic_query_test build/explanation_composition_test build/partial_runtime_test build/raw_completion_test build/source_continuity_test build/semantic_views_runtime_test build/polar_semantic_graph_test build/document_semantics_test build/clause_views_test build/read_scope_test build/expanded_semantics_runtime_test build/polar_frame_test build/polar_verbframe_test build/semantic_retrieval_test build/discourse_reformulate_test build/report_projection_test build/request_forms_test build/reference_alignment_test build/polar_inference_test build/nominal_relations_test build/event_chain_test build/broad_choice_test build/reading_composition_test build/wide_runtime_test build/broad_extract_test build/broad_polar_test build/discourse_expand_test build/wide_reading_test build/reading-expansion-test build/port-test build/value-test build/state-test build/chat-test build/modular-reading-test
	./build/score_author_test
	./build/score_reading_test
	./build/score_contract_realize_test
	./build/score_contract_parse_test
	./build/protection_valency_test
	./build/growth_numeric_test
	./build/valency_growth_test
	./build/growth_semantic_test
	./build/growth_context_test
	./build/c24_catalog_test
	./build/c23_source_coordinate_test
	./build/c23_document_meaning_test
	./build/c23_narrative_quote_test
	./build/c23_semantic_reconstruction_test
	./build/c22_semantic_flow_test
	./build/c22_wh_semantics_test
	./build/c22_context_semantics_test
	./build/c22_causal_semantics_test
	./build/hds_entity_identity_growth_test
	./build/hds_wh_growth_test
	./build/hds_mental_report_growth_test
	./build/hds_quantity_growth_test
	./build/discourse_growth_test
	./build/narrative_roles_growth_test
	./build/hds_relation_chain_test
	./build/hds_polar_growth_test
	./build/hds_spatial_state_test
	./build/hds_source_continuity_test
	./build/hds_paraphrase_requests_test
	./build/hds_activity_collection_test
	./build/hds_condition_time_test
	./build/hds_quote_records_test
	./build/hds_lists_composition_test
	./build/hds_runtime_growth_test
	./build/hds_adopted_context_test
	./build/hds_report_test
	./build/hds_causal_projection_test
	./build/hds_logic_test
	./build/hds_causal_adapter_test
	./build/hds_quantity_compare_test
	./build/hds_docgraph_adapter_test
	./build/hds_relations_test
	./build/hds_context_test
	./build/hds_projection_test
	./build/hds_nominal_test
	./build/hds_event_test
	./build/hds_reading_test
	./build/port-test
	./build/value-test
	./build/state-test
	./build/chat-test
	./build/modular-reading-test
	./build/reading-expansion-test
	./build/broad_extract_test
	./build/broad_polar_test
	./build/discourse_expand_test
	./build/wide_reading_test
	./build/wide_runtime_test
	./build/event_chain_test
	./build/broad_choice_test
	./build/reading_composition_test
	./build/reference_alignment_test
	./build/polar_inference_test
	./build/nominal_relations_test
	./build/polar_frame_test
	./build/polar_verbframe_test
	./build/semantic_retrieval_test
	./build/discourse_reformulate_test
	./build/report_projection_test
	./build/request_forms_test
	./build/expanded_semantics_runtime_test
	./build/polar_semantic_graph_test
	./build/document_semantics_test
	./build/clause_views_test
	./build/read_scope_test
	./build/semantic_views_runtime_test
	./build/source_continuity_test
	./build/semantic_query_test
	./build/explanation_composition_test
	./build/raw_completion_test
	./build/partial_runtime_test
	./build/next_assertion_test
	./build/next_partial_context_test
	./build/next_entity_composition_test
	./build/next_causal_link_test
	./build/next_discourse_clause_test
	./build/next_manner_test
	./build/next_relation_lists_test
	./build/next_infer_state_test
	./build/next_discourse_dialogue_test
	./build/exp_context_binding_test
	./build/exp_context_ellipsis_test
	./build/exp_extract_adjunct_test
	./build/exp_extract_frame_test
	./build/exp_polar_clause_test
	./build/exp_polar_event_test
	./build/exp_polar_reference_test
	./build/exp_context_attribute_test
	./build/exp_repair_test
	./build/exp_context_anchor_test
	./build/exp_extract_description_test
	./build/exp_extract_measure_test
	./build/exp_extract_reason_test
	./build/exp_polar_quantified_test
	./build/exp_polar_class_test
	./build/exp2_context_choice_test
	./build/exp2_context_compare_test
	./build/exp2_context_coreference_test
	./build/exp2_context_nominal_test
	./build/exp2_context_pair_test
	./build/exp2_context_polar_test
	./build/exp2_extract_actions_test
	./build/exp2_extract_circumstance_test
	./build/exp2_extract_modifier_test
	./build/exp2_extract_parallel_test
	./build/exp2_extract_paraphrase_test
	./build/exp2_extract_possession_test
	./build/exp2_extract_predicate_test
	./build/exp2_extract_splitquote_test
	./build/exp2_polar_actuality_test
	./build/exp2_polar_boolean_test
	./build/exp2_polar_counterfactual_test
	./build/exp2_polar_order_test
	./build/exp2_polar_particle_test
	./build/exp2_query_coordinates_test
	./build/exp2_source_parenthesis_test
	./build/exp2_context_collective_test
	./build/exp2_polar_time_test
	./build/exp2_runtime_test
	./build/exp3_context_event_test
	./build/exp3_context_history_test
	./build/exp3_context_transfer_test
	./build/exp3_extract_causalchain_test
	./build/exp3_extract_classification_test
	./build/exp3_extract_total_test
	./build/exp3_polar_frequency_test
	./build/exp3_polar_measure_test
	./build/exp3_polar_space_test
	./build/exp3_legacy_lane_test
	./build/exp5_ref_test
	./build/exp5_wh_extra_test
	./build/exp6_wh_test
	./build/exp6_conjunction_test
	./build/exp5_polar_test
	./build/exp5_runtime_test
	./build/exp5_wh_test
	./build/exp5_query_test
	./build/exp4_ctx_runtime_test
	./build/exp4_ctx_scope_test
	./build/exp4_ctx_action_test
	./build/exp4_ctx_confirm_test
	./build/exp4_ctx_parallel_test
	./build/exp4_ctx_quote_test
	./build/exp4_ctx_referent_test
	./build/exp4_ctx_sequence_test
	./build/exp4_polar_test
	./build/exp4_source_views_test
	./build/exp4_wh_test
	./build/next_runtime_test
	./build/next_discourse_activity_test
	./build/next_discourse_test
	./build/next_infer_conditional_test
	./build/next_infer_test
	./build/next_relation_structured_test
	./build/next_relation_test
clean:
	rm -rf build

# 日本語基底能力の独立試験。
build/ja_instruction_test build/ja_artifact_test build/ja_quant_test build/ja_read_coordinates_test build/ja_knowledge_expansion_test build/ja_knowledge_composition_test build/ja_transform_test build/ja_graph_test build/ja_discourse_test build/ja_formula_test build/ja_knowledge_mass_test build/ja_work_test build/ja_story_test build/ja_table_test build/ja_morphx_test build/ja_grammar_test build/ja_formula_extended_test build/ja_knowledge_mass3_test: build/%: tests/%.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
test: test-ja-capabilities
.PHONY: test-ja-capabilities
test-ja-capabilities: build/ja_instruction_test build/ja_artifact_test build/ja_quant_test build/ja_read_coordinates_test build/ja_knowledge_expansion_test build/ja_knowledge_composition_test build/ja_transform_test build/ja_graph_test build/ja_discourse_test build/ja_formula_test build/ja_knowledge_mass_test build/ja_work_test build/ja_story_test build/ja_table_test build/ja_morphx_test build/ja_grammar_test build/ja_formula_extended_test build/ja_knowledge_mass3_test
	./build/ja_instruction_test
	./build/ja_artifact_test
	./build/ja_quant_test
	./build/ja_read_coordinates_test
	./build/ja_knowledge_expansion_test
	./build/ja_knowledge_composition_test
	./build/ja_transform_test
	./build/ja_graph_test
	./build/ja_discourse_test
	./build/ja_formula_test
	./build/ja_knowledge_mass_test
	./build/ja_work_test
	./build/ja_story_test
	./build/ja_table_test
	./build/ja_morphx_test
	./build/ja_grammar_test
	./build/ja_formula_extended_test
	./build/ja_knowledge_mass3_test

# Universal meaning capability tests (not official evaluation).
build/u_discourse_runtime_test build/u_discourse_test build/u_event_semantic_test build/u_gen_test build/u_quant_test build/u_runtime_test: build/%: tests/%.c build/libminidora-chat.a build/libminidora-decision.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -lm $(WEBLIBS) -o $@
test: test-universal-capabilities
.PHONY: test-universal-capabilities
test-universal-capabilities: build/u_discourse_runtime_test build/u_discourse_test build/u_event_semantic_test build/u_gen_test build/u_quant_test build/u_runtime_test
	./build/u_discourse_runtime_test
	./build/u_discourse_test
	./build/u_event_semantic_test
	./build/u_gen_test
	./build/u_quant_test
	./build/u_runtime_test

# Private source-coordinate providers share the reading translation unit.
build/chat_score_reading.o: src/chat_source_views_private.h src/chat_source_assertions_private.h src/chat_source_clausegraph_private.h
