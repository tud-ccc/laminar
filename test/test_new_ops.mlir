//test_new_ops.mlir

lf.reactor @Sender {
        lf.output @out : i32
        lf.timer @t offset = 0 period = 1000000000
        lf.action @a : i32 {kind = "logical"}
        lf.state @count : i32 = 0
        
        lf.reaction triggers = [@t] effects = [@out, @a] {
            %c42 = arith.constant 42 : i32
            lf.set @out = %c42 : i32
            lf.schedule @a(%c42 : i32) delay = 100000000
            lf.print "Sent value: " %c42 : i32
            lf.log "info" "Timer triggered"
            lf.return
        }
    }

    lf.reactor @Receiver {
        lf.input @in : i32
        lf.output @out : i64
        lf.action @b {kind = "physical", min_delay = 1000}
        
        lf.reaction triggers = [@in] effects = [@out] {
            %has_in = lf.present @in : i1
            %val = lf.get @in : i32
            %val64 = lf.cast %val : i32 to i64
            
            %zero = arith.constant 0 : i32
            %cond = arith.cmpi sge, %val, %zero : i32
            lf.assert %cond, "Value must be non-negative"
            
            lf.set @out = %val64 : i64
            lf.log "debug" "Received" %val : i32
            lf.print %val : i32
            lf.return
        }
    }

    lf.reactor @Main {
        lf.instance @s of @Sender
        lf.instance @r of @Receiver
        
        //  ConnectionOp
        lf.connection @s::@out -> @r::@in
        
        //  DelayOp 
        lf.delay @s::@out -> @r::@in after = 500000000
    }