// Preserve the exact conditional status query: its second argument is
// ROLE_ID, not a zero-based player index. Addition wraps as a signed word.
interface StudyStudent { role:number; level:number }
interface StudyCandidate extends StudyStudent {
    magic:number; element:number; cost:number; minimum:number; paid:number;
    available:number; invested:number; remaining:number;
}
function studyAllowance(x:StudyStudent):{value:number} {
    return {value:(x.level + (x.role===2 ? 9 : 4)) | 0};
}
function studyAdmission(x:StudyCandidate):{allowed:number} {
    return {allowed:x.remaining>=x.cost && x.invested>=x.minimum ? 1 : 0};
}
