//test_new_ops_2.mlir

    lf.reactor @TestLFOps() -> () {
        lf.input @in : i32
        lf.timer @t period = 1000000000
        
        lf.reaction triggers = [@t] {
            %time, %microstep = lf.tag : i64, i32
            %elapsed_log = lf.elapsed_logical : i64
            %elapsed_phys = lf.elapsed_physical : i64
            
            lf.print "Time: " %time : i64
            lf.print "Microstep: " %microstep : i32
            lf.print "Elapsed logical: " %elapsed_log : i64
            lf.print "Elapsed physical: " %elapsed_phys : i64
            
            lf.return
        }
        
        lf.reaction triggers = [@in] {
            %val = lf.get @in : i32
            lf.print "Requesting stop..."
            lf.request_stop
            lf.return
        }
    }
