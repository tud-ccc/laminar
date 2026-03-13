// RUN: rflow-opt %s
rflow.reactor @Sender() -> i32 {
    rflow.trigger @t timer (0, 1 sec)
    
    rflow.reaction @send() -> i32 {
        %c = arith.constant 42 : i32
        rflow.return %c : i32
    } {triggers = [@t]}
}

rflow.reactor @Receiver(%in: i32) {
    rflow.reaction @handle(%val: i32) {
        rflow.print %val : i32
        rflow.return
    } {triggers = [@in]}
}

rflow.reactor @Main() {
    %out = rflow.instance @Sender as @s() : () -> i32
    rflow.instance @Receiver as @r(%out) : (i32) -> ()
}