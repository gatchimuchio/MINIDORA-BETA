cmake_minimum_required(VERSION 3.16)
project(minidora_c_beta LANGUAGES C)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
option(MD_WEB "Enable native host WebRun transport" ON)
if(MSVC)
  add_compile_options(/utf-8 /W4 /UNDEBUG)
else()
  add_compile_options(-Wall -Wextra -Wpedantic -Werror -UNDEBUG)
endif()
add_library(minidora-decision STATIC src/移植.c src/値.c src/状態.c)
target_include_directories(minidora-decision PUBLIC include)
add_library(minidora-chat-lib STATIC src/chat_hds_valency_change.c src/chat_hds_valency_communication.c src/chat_hds_valency_creation.c src/chat_hds_valency_exchange.c src/chat_hds_valency_institution.c src/chat_hds_valency_knowledge.c src/chat_hds_valency_movement.c src/chat_hds_valency_nature.c src/chat_hds_valency_physical.c src/chat_hds_valency_purpose.c src/chat_hds_valency_quad.c src/chat_hds_valency_social.c src/chat_hds_valency_time.c src/chat_hds_valency_transfer.c src/chat_hds_catalog_properties1.c src/chat_hds_catalog_properties2.c src/chat_hds_catalog_properties3.c src/chat_hds_catalog_properties4.c src/chat_hds_catalog.c src/chat_hds_catalog_identity.c src/chat_hds_catalog_social.c src/chat_hds_catalog_place.c src/chat_hds_catalog_artifact.c src/chat_hds_catalog_transfer.c src/chat_hds_catalog_activity.c src/chat_hds_catalog_communication.c src/chat_hds_catalog_state.c src/chat_hds_catalog_knowledge.c src/chat_hds_catalog_phrasal.c src/chat_hds_catalog_institution.c src/chat_hds_catalog_nature.c src/chat_hds_source_coordinate.c src/chat_hds_semantic_flow.c src/chat_hds_polar_compound.c src/chat_hds_relation_chain.c src/chat_hds_polar_growth.c src/chat_hds_meaning.c src/chat_hds_relation_view.c src/chat_hds_relation_kinship.c src/chat_hds_relations.c src/chat_hds_context.c src/chat_hds_context_bind.c src/chat_hds_projection.c src/chat_hds_reading.c src/chat_hds_nominal.c src/chat_hds_event.c src/chat_text.c src/chat_knowledge.c src/chat_lexicon.c src/chat_language.c src/chat_semantic.c src/chat_surface.c src/chat_translate.c src/chat_morph.c src/chat_openverb.c src/chat_event.c src/chat_explain.c src/chat_compose.c src/chat_docplan.c src/chat_task.c src/chat_content.c src/chat_author.c src/chat_reading.c src/chat_read_retrieval.c src/chat_context_expand.c src/chat_grounded_reason.c src/chat_read_dispatch.c src/chat_document_overview.c src/chat_temporal_reason.c src/chat_read_paraphrase.c src/chat_quote_roles.c src/chat_spatial_reason.c src/chat_semantic_polar.c src/chat_source_reference.c src/chat_numeric_truth.c src/chat_broad_extract.c src/chat_broad_polar.c src/chat_discourse_expand.c src/chat_read_explanation.c src/chat_read_query_projection.c src/chat_read_source_projection.c src/chat_read_wide_dispatch.c src/chat_read_registry.c src/chat_next_relation_lists.c src/chat_next_infer_state.c src/chat_next_discourse_dialogue.c src/chat_next_entity_composition.c src/chat_next_causal_link.c src/chat_next_discourse_clause.c src/chat_next_manner.c src/chat_exp_context_attribute.c src/chat_exp_context_binding.c src/chat_exp_context_ellipsis.c src/chat_exp_extract_adjunct.c src/chat_exp_extract_description.c src/chat_exp_extract_frame.c src/chat_exp_extract_reason.c src/chat_exp_polar_clause.c src/chat_exp_polar_event.c src/chat_exp_polar_reference.c src/chat_exp_query_lexical.c src/chat_exp_query_repair.c src/chat_exp_route.c src/chat_exp_source_view.c src/chat_exp_extract_measure.c src/chat_exp_polar_quantified.c src/chat_exp_typography.c src/chat_exp_context_anchor.c src/chat_exp_polar_class.c src/chat_exp2_context_choice.c src/chat_exp2_context_compare.c src/chat_exp2_context_coreference.c src/chat_exp2_context_nominal.c src/chat_exp2_context_pair.c src/chat_exp2_context_polar.c src/chat_exp2_extract_actions.c src/chat_exp2_extract_circumstance.c src/chat_exp2_extract_modifier.c src/chat_exp2_extract_parallel.c src/chat_exp2_extract_paraphrase.c src/chat_exp2_extract_possession.c src/chat_exp2_extract_predicate.c src/chat_exp2_extract_splitquote.c src/chat_exp2_polar_actuality.c src/chat_exp2_polar_boolean.c src/chat_exp2_polar_counterfactual.c src/chat_exp2_polar_order.c src/chat_exp2_polar_particle.c src/chat_exp2_query_coordinates.c src/chat_exp2_source_parenthesis.c src/chat_exp2_context_collective.c src/chat_exp2_polar_time.c src/chat_exp3_context_event.c src/chat_exp3_context_history.c src/chat_exp3_context_transfer.c src/chat_exp3_extract_causalchain.c src/chat_exp3_extract_classification.c src/chat_exp3_extract_total.c src/chat_exp3_polar_frequency.c src/chat_exp3_polar_measure.c src/chat_exp3_polar_space.c src/chat_exp3_legacy_wide.c src/chat_exp4_ctx_action.c src/chat_exp4_ctx_confirm.c src/chat_exp4_ctx_parallel.c src/chat_exp4_ctx_quote.c src/chat_exp4_ctx_referent.c src/chat_exp4_ctx_scope.c src/chat_exp4_ctx_sequence.c src/chat_exp4_polar_alignment.c src/chat_exp4_polar_contrast.c src/chat_exp4_polar_existence.c src/chat_exp4_polar_privation.c src/chat_exp4_polar_projection.c src/chat_exp4_route.c src/chat_exp5_route.c src/chat_exp6_wh_conjunction.c src/chat_exp6_wh_count.c src/chat_exp6_wh_difference.c src/chat_exp5_query_embed.c src/chat_exp5_wh_classfield.c src/chat_exp5_wh_calendar.c src/chat_exp5_polar_continuity.c src/chat_exp5_role_correction.c src/chat_exp5_polar_inverse.c src/chat_exp5_wh_reduced.c src/chat_exp5_wh_quantity.c src/chat_exp5_wh_duration.c src/chat_exp5_wh_causal.c src/chat_exp5_wh_attribute.c src/chat_exp5_ref_quote.c src/chat_exp5_ref_possessive.c src/chat_exp5_ref_ellipsis.c src/chat_exp5_ref_definite.c src/chat_exp5_ref_chain.c src/chat_exp5_polar_universal.c src/chat_exp5_polar_location.c src/chat_exp5_polar_kinship.c src/chat_exp4_source_apposition.c src/chat_exp4_source_coordination.c src/chat_exp4_source_participle.c src/chat_exp4_source_subordinate.c src/chat_exp4_source_views.c src/chat_exp4_wh_alias.c src/chat_exp4_wh_complement.c src/chat_exp4_wh_event.c src/chat_exp4_wh_frames.c src/chat_exp4_wh_nominal.c src/chat_next_assertion.c src/chat_next_partial_context.c src/chat_next_discourse_activity.c src/chat_next_discourse_anchor.c src/chat_next_discourse_followup.c src/chat_next_discourse_projection.c src/chat_next_infer_compare.c src/chat_next_infer_conditional.c src/chat_next_infer_logic.c src/chat_next_infer_quantities.c src/chat_next_infer_time.c src/chat_next_relation_nominal.c src/chat_next_relation_relative.c src/chat_next_relation_roles.c src/chat_next_relation_structured.c src/chat_read_completeness.c src/chat_semantic_query.c src/chat_explanation_composition.c src/chat_source_continuity.c src/chat_polar_semantic_graph.c src/chat_document_semantics.c src/chat_read_clause_views.c src/chat_read_scope.c src/chat_polar_frame.c src/chat_polar_verbframe.c src/chat_semantic_retrieval.c src/chat_discourse_reformulate.c src/chat_read_report.c src/chat_read_request_forms.c src/chat_polar_inference.c src/chat_nominal_relations.c src/chat_reference_alignment.c src/chat_event_chain.c src/chat_broad_choice.c src/chat_read_composition.c src/chat_quantity_reason.c src/chat_request.c src/chat_revision.c src/chat_logic.c src/chat_relation.c src/chat_plan.c src/chat_narrative.c src/chat_scene.c src/chat_passage.c src/chat_compute.c src/chat_web.c src/chat_http.c src/chat_retrieve.c src/chat_contract.c src/chat_form.c src/chat_unicode.c src/chat_lexical.c src/chat_docgraph.c src/chat_converse.c src/chat_meaning.c src/chat_sessionfact.c src/chat_concept.c src/chat_textplan.c src/chat_discussion.c src/chat_deliberate.c src/chat_goalplan.c src/chat_infer.c src/chat_categorical.c src/chat_ground.c src/chat_synthesis.c src/chat_writeplan.c src/chat_prose.c src/chat_constraintgen.c src/chat_runtime.c)
target_sources(minidora-chat-lib PRIVATE src/chat_hds_valency_protection.c
  src/chat_hds_valency_attachment.c
  src/chat_hds_valency_evaluation.c
  src/chat_hds_valency_compliance.c
  src/chat_hds_valency_journey.c
  src/chat_growth_route.c
  src/chat_growth_ratio.c
  src/chat_growth_partwhole.c
  src/chat_growth_respective.c
  src/chat_growth_exception.c
  src/chat_growth_ordinal.c
  src/chat_growth_reciprocal.c
  src/chat_growth_pair_source.c
  src/chat_growth_pair_context.c)
target_sources(minidora-chat-lib PRIVATE src/chat_score_author.c src/chat_score_reading.c)
target_sources(minidora-chat-lib PRIVATE src/chat_ja_quant_parse.c src/chat_ja_quant_measure.c src/chat_ja_quant_set.c src/chat_ja_quant_time.c src/chat_ja_read_scope.c src/chat_ja_read_lexical.c src/chat_ja_read_event.c src/chat_ja_read_nominal.c src/chat_ja_read_existential.c src/chat_ja_read_project.c src/chat_ja_read_route.c)
target_sources(minidora-chat-lib PRIVATE src/chat_ja_instruction.c src/chat_ja_instruction_count.c src/chat_ja_instruction_literal.c src/chat_ja_artifact_schema.c src/chat_ja_artifact_parse.c src/chat_ja_artifact_render.c)
target_sources(minidora-chat-lib PRIVATE src/chat_ja_knowledge.c src/chat_ja_knowledge_parse.c src/chat_ja_knowledge_matrix.c src/chat_ja_knowledge_render.c src/chat_ja_knowledge_hierarchy.c src/chat_ja_knowledge_select.c)
target_sources(minidora-chat-lib PRIVATE src/chat_ja_transform.c src/chat_ja_transform_parse.c src/chat_ja_transform_classify.c src/chat_ja_transform_records.c src/chat_ja_surface.c)
target_sources(minidora-chat-lib PRIVATE src/chat_ja_graph_logic.c src/chat_ja_graph_parse.c src/chat_ja_graph_relations.c src/chat_ja_graph_route.c src/chat_ja_graph_space.c src/chat_ja_discourse_compound.c src/chat_ja_discourse_condition.c src/chat_ja_discourse_core.c src/chat_ja_discourse_graph.c src/chat_ja_discourse_projection.c src/chat_ja_discourse_quote.c src/chat_ja_discourse_reference.c src/chat_ja_formula.c src/chat_ja_formula_engineering.c src/chat_ja_formula_parse.c src/chat_ja_formula_physics.c)
target_link_libraries(minidora-chat-lib PUBLIC minidora-decision)
if(NOT MSVC)
  target_link_libraries(minidora-chat-lib PUBLIC m)
endif()
if(MD_WEB)
  if(WIN32)
    target_compile_definitions(minidora-chat-lib PRIVATE MD_WITH_WINHTTP)
    target_link_libraries(minidora-chat-lib PUBLIC winhttp)
  else()
    find_package(CURL REQUIRED)
    target_compile_definitions(minidora-chat-lib PRIVATE MD_WITH_CURL)
    target_link_libraries(minidora-chat-lib PUBLIC CURL::libcurl)
  endif()
endif()
add_executable(minidora-chat src/chat_main.c)
target_link_libraries(minidora-chat PRIVATE minidora-chat-lib)
add_custom_command(TARGET minidora-chat POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data" "$<TARGET_FILE_DIR:minidora-chat>/data")
install(TARGETS minidora-chat RUNTIME DESTINATION .)
install(FILES data/knowledge.tsv data/vocabulary.tsv data/lexicon.bin data/lexicon-fra.bin data/lexicon-ita.bin data/lexicon-por.bin data/lexicon-spa.bin data/lexicon-rus.bin data/lexicon-hin.bin data/lexicon-cmn.bin data/multilingual-lexicon-NOTICE.md data/spelling-enable.bin data/spelling-yawl.bin data/spelling-enable-NOTICE.txt data/lexicon-build.txt data/lexicon-english-LICENSE.txt data/lexicon-japanese-LICENSE.txt DESTINATION data)
install(DIRECTORY data/multilingual-licenses DESTINATION data)
install(FILES UNICODE-NOTICE.txt LEXICAL-NOTICE.txt DESTINATION .)
enable_testing()
foreach(pair IN ITEMS "port;移植試験" "value;値試験" "state;状態試験")
  list(GET pair 0 target)
  list(GET pair 1 source)
  add_executable(${target}-test tests/${source}.c)
  target_link_libraries(${target}-test PRIVATE minidora-decision)
  add_test(NAME ${target} COMMAND ${target}-test)
endforeach()
add_executable(chat-test tests/chat_test.c)
target_link_libraries(chat-test PRIVATE minidora-chat-lib)
add_test(NAME chat COMMAND chat-test)
set_tests_properties(chat PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(modular-reading-test tests/modular_reading_test.c)
target_link_libraries(modular-reading-test PRIVATE minidora-chat-lib)
add_test(NAME modular-reading COMMAND modular-reading-test)
set_tests_properties(modular-reading PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(reading-expansion-test tests/reading_expansion_test.c)
target_link_libraries(reading-expansion-test PRIVATE minidora-chat-lib)
add_test(NAME reading-expansion COMMAND reading-expansion-test)
set_tests_properties(reading-expansion PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(protection-valency-test tests/protection_valency_test.c)
target_link_libraries(protection-valency-test PRIVATE minidora-chat-lib)
add_test(NAME protection-valency COMMAND protection-valency-test)
set_tests_properties(protection-valency PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

foreach(t IN ITEMS c24_catalog_test c23_source_coordinate_test c23_document_meaning_test c23_narrative_quote_test c23_semantic_reconstruction_test c22_semantic_flow_test c22_wh_semantics_test c22_context_semantics_test c22_causal_semantics_test hds_entity_identity_growth_test hds_wh_growth_test hds_mental_report_growth_test hds_quantity_growth_test discourse_growth_test narrative_roles_growth_test hds_relation_chain_test hds_polar_growth_test hds_spatial_state_test hds_source_continuity_test hds_paraphrase_requests_test hds_activity_collection_test hds_condition_time_test hds_quote_records_test hds_lists_composition_test hds_runtime_growth_test hds_adopted_context_test hds_report_test hds_causal_projection_test hds_logic_test hds_causal_adapter_test hds_quantity_compare_test hds_docgraph_adapter_test hds_relations_test hds_context_test hds_projection_test hds_nominal_test hds_event_test hds_reading_test exp6_wh_test exp6_conjunction_test exp5_polar_test exp5_wh_extra_test exp5_ref_test exp5_runtime_test exp5_wh_test exp5_query_test exp4_ctx_runtime_test exp4_ctx_scope_test exp4_ctx_action_test exp4_ctx_confirm_test exp4_ctx_parallel_test exp4_ctx_quote_test exp4_ctx_referent_test exp4_ctx_sequence_test exp4_polar_test exp4_source_views_test exp4_wh_test exp3_legacy_lane_test exp3_polar_space_test exp3_polar_measure_test exp3_polar_frequency_test exp3_extract_total_test exp3_extract_classification_test exp3_extract_causalchain_test exp3_context_transfer_test exp3_context_history_test exp3_context_event_test exp2_runtime_test exp2_polar_time_test exp2_context_collective_test exp2_source_parenthesis_test exp2_query_coordinates_test exp2_polar_particle_test exp2_polar_order_test exp2_polar_counterfactual_test exp2_polar_boolean_test exp2_polar_actuality_test exp2_extract_splitquote_test exp2_extract_predicate_test exp2_extract_possession_test exp2_extract_paraphrase_test exp2_extract_parallel_test exp2_extract_modifier_test exp2_extract_circumstance_test exp2_extract_actions_test exp2_context_polar_test exp2_context_pair_test exp2_context_nominal_test exp2_context_coreference_test exp2_context_compare_test exp2_context_choice_test exp_polar_class_test exp_polar_quantified_test exp_extract_reason_test exp_extract_measure_test exp_extract_description_test exp_context_anchor_test exp_repair_test exp_context_attribute_test exp_polar_reference_test exp_polar_event_test exp_polar_clause_test exp_extract_frame_test exp_extract_adjunct_test exp_context_ellipsis_test exp_context_binding_test next_entity_composition_test next_causal_link_test next_discourse_clause_test next_manner_test next_relation_lists_test next_infer_state_test next_discourse_dialogue_test next_runtime_test next_partial_context_test next_assertion_test next_discourse_activity_test next_discourse_test next_infer_conditional_test next_infer_test next_relation_structured_test next_relation_test semantic_query_test explanation_composition_test partial_runtime_test raw_completion_test source_continuity_test semantic_views_runtime_test polar_semantic_graph_test document_semantics_test clause_views_test read_scope_test expanded_semantics_runtime_test polar_frame_test polar_verbframe_test semantic_retrieval_test discourse_reformulate_test report_projection_test request_forms_test reference_alignment_test polar_inference_test nominal_relations_test event_chain_test broad_choice_test reading_composition_test wide_runtime_test broad_extract_test broad_polar_test discourse_expand_test wide_reading_test)
  add_executable(${t} tests/${t}.c)
  target_link_libraries(${t} PRIVATE minidora-chat-lib)
  add_test(NAME ${t} COMMAND ${t})
  set_tests_properties(${t} PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()

foreach(t IN ITEMS growth_numeric_test valency_growth_test growth_semantic_test growth_context_test score_author_test score_reading_test score_contract_realize_test score_contract_parse_test ja_instruction_test ja_artifact_test ja_quant_test ja_read_coordinates_test ja_knowledge_expansion_test ja_knowledge_composition_test ja_transform_test ja_graph_test ja_discourse_test ja_formula_test ja_knowledge_mass_test)
  add_executable(${t} tests/${t}.c)
  target_link_libraries(${t} PRIVATE minidora-chat-lib)
  add_test(NAME ${t} COMMAND ${t})
  set_tests_properties(${t} PROPERTIES WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()
