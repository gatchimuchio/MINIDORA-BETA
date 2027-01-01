/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
/* A domain-specific planning inventory. Entries are proposed operations,
 * not observations about a user, completed work or factual assertions.
 * Literal topic text remains the original ownership coordinate. */
typedef struct {const char *key,*aliases;const char *steps[10];} Domain;
static const Domain domains[]={
 {"ソフトウェア","software|coding|programming|website|app development|application development|software project|web development",
 {"Identify the intended users and write acceptance criteria for the most important use case.","Map input and output data, including validation and error handling.","Draw the component boundaries and choose a minimal testable implementation.","Track dependencies and their versions in a reproducible build environment.","Implement the required functions with source control and an isolated test setup.","Test normal inputs, boundary values, invalid data, and failure recovery.","Review data handling, access permissions, and deployment settings.","Prepare installation instructions, a rollback path, and a maintenance owner.","Collect feedback from a small trial before extending the release.","Record known limitations and outstanding requests separately from completed work."}},
 {"学習","study|studying|learning|revision|exam preparation|training course",
 {"Define the specific skills or concepts that must be learned.","Check current understanding with a short exercise before selecting materials.","Break the material into prerequisite concepts and later applications.","Schedule focused work with regular opportunities for rest.","Use retrieval practice instead of relying only on rereading.","Work through representative exercises and explain the reasoning aloud.","Record errors by concept and revisit the missing prerequisite.","Apply the skill to a new example rather than repeating familiar questions.","Check progress against the original learning objectives.","Adjust the next study session using the recorded errors."}},
 {"会議行事","meeting|conference|workshop|event|seminar|community event|party",
 {"State the event purpose and who should attend.","Choose an accessible venue or meeting channel and confirm its capacity.","Prepare an agenda with intervals, responsible people, and clear outcomes.","Confirm invitations and offer a means to request accessibility accommodations.","Check equipment, materials, and the contact details of organizers.","Reserve time for questions, transitions, and unexpected delays.","Assign someone to record decisions, questions, and action items.","Check that any follow-up actions have owners and dates.","Share a short summary and collect feedback from participants.","Archive the final materials and update the plan for the next event."}},
 {"文章編集","writing|essay|article|report|blog|newsletter|presentation",
 {"Identify the intended reader and the central message.","Create an outline that separates the claim, its grounds, and the conclusion.","Collect reliable source material and retain the provenance of each quotation.","Draft the main sections before polishing sentences.","Check that every paragraph contributes directly to the intended argument.","Replace ambiguous pronouns and unexplained terminology with clear references.","Review transitions, examples, and counterarguments for logical consistency.","Verify factual claims, names, figures, and source attributions.","Read the revised draft for unnecessary repetition and inconsistent tone.","Check final formatting against the requested publication requirements."}},
 {"移動旅行","travel|trip|journey|vacation|holiday|field trip",
 {"Confirm the destination, dates, travel preferences, and budget.","Check entry requirements and the validity of necessary travel documents.","Research transportation and accommodation options with cancellation terms.","Plan nearby activities together and leave unallocated time.","Check accessibility, opening hours, weather contingencies, and local conditions.","Keep offline copies of essential bookings and contact information.","Pack according to the activities, transport limits, and local climate.","Set aside time for meals, breaks, and transfers between locations.","Reconfirm departure arrangements and allow a buffer for delays.","Review the itinerary for unrealistic timing and avoidable cost."}},
 {"園芸","garden|gardening|plants|vegetable garden|planting",
 {"Observe available sunlight, drainage, temperature, and growing space.","Choose plants suited to the observed site and the season.","Check soil conditions before making amendments or selecting containers.","Prepare a watering plan suited to the plants and local conditions.","Label plants with their variety and planting date.","Monitor growth, soil moisture, and visible signs of stress.","Remove weeds without damaging the plants you intend to keep.","Check pest problems before choosing a targeted response.","Record harvests or flowering and adjust plant support where needed.","Review the results and select changes for the next growing season."}},
 {"整理","organization|organizing|decluttering|moving house|moving home|inventory",
 {"List the spaces or categories to be organized and define their boundaries.","Separate items that must stay accessible from those rarely used.","Assign a temporary holding area for undecided items.","Label storage by function rather than hiding items behind unrelated categories.","Check ownership before discarding, donating, or moving shared property.","Keep relevant documents or fragile items in appropriate containers.","Make a simple inventory and record missing or damaged items.","Clear access paths and ensure frequently used objects remain reachable.","Review which categories need a better long-term arrangement.","Set a future review date so accumulated items do not go unnoticed."}},
 {"採用面談","interview|job application|job interview|career preparation|resume",
 {"Review the role requirements and identify relevant experience.","Prepare concise examples that describe your actions and observable results.","Identify skills that need further evidence or preparation.","Practice explaining a project without relying on unexplained jargon.","Prepare questions about responsibilities, expectations, and team collaboration.","Verify dates and claims in application materials against your records.","Confirm the interview location or connection details and prepare materials.","Ask clarifying questions when expectations are ambiguous.","Record points that require follow-up after the interview.","Send any promised follow-up materials through the agreed channel."}},
 {"環境","sustainability|environment|recycling|waste reduction|energy efficiency",
 {"Define the boundary of the activity and the environmental outcome to improve.","Record the current consumption or waste streams before making changes.","Identify avoidable losses and opportunities to reduce unnecessary inputs.","Compare alternative actions for resource use, durability, and maintenance.","Consult the people responsible for the affected operations.","Test a small change and monitor its direct effects.","Check for unintended consequences or shifting impacts elsewhere.","Document costs, assumptions, and measurable changes.","Set responsibilities for monitoring and continued maintenance.","Review the result against the baseline and decide on the next intervention."}},
 {"事業企画","business|startup|product launch|marketing|business plan|small business",
 {"Identify the specific customer need the proposed offering addresses.","Check whether potential users experience that problem and how they solve it today.","Define the smallest testable offering and its value proposition.","Estimate fixed costs, variable costs, and operational constraints.","Identify channels for reaching users and compare realistic alternatives.","Test the offering with a limited group before committing major resources.","Document user feedback and distinguish requests from confirmed demand.","Define service, fulfillment, and support responsibilities.","Track results against the planned indicators and investigate deviations.","Use the evidence to decide whether to continue, redesign, or stop."}}
};
static bool domain_match(const char *topic,const char *aliases){
 for(const char *a=aliases;*a;){
  const char *z=strchr(a,'|');size_t n=z?(size_t)(z-a):strlen(a);
  char *key=chat_slice(a,n);if(!key)return false;
  bool found=chat_ascii_word_match(topic,key);free(key);if(found)return true;
  if(!z)break;
  a=z+1;
 }return false;
}
bool ug_domain_role(const UgWriting *p,size_t i,ChatBuf *b,bool *found){
 *found=false;
 if(p->locale!=UG_EN||i>=10||(p->genre!=UG_CHECKLIST&&p->genre!=UG_BRAINSTORM&&p->genre!=UG_WORKSHOP&&p->genre!=UG_AGENDA&&p->genre!=UG_LESSON))return true;
 const Domain *d=NULL;
 for(size_t j=0;j<sizeof domains/sizeof *domains;j++)if(domain_match(p->topic,domains[j].aliases)){
  if(d)return true; /* Ambiguous domain: retain the generic role instead. */
  d=&domains[j];
 }
 if(!d)return true;
 *found=true;return cb_fmt(b,"%s: %s",p->topic,d->steps[i]);
}
