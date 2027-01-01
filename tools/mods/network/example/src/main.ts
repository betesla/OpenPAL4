// Local presentation policy only: invitations and sockets belong to the host.
function init(): number { return 1; }
function ghostOpacity(visible: number): number { return visible ? modSetting("opacity") : 0; }
function consumeGameInput(chatFocused: number): number { return chatFocused ? 0 : 1; }
